#include "speech.h"
#include "audio_decode.h"
#include "board/board.h"
#include "driver/i2s_std.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_rom_crc.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include <atomic>
#include <cstring>

namespace kt::speech {
namespace {
constexpr int Chunk = 220;
constexpr int DmaBuffers = 4;
constexpr int MusicFade = OutputRate * 30 / 1000;
struct Command { Plan plan; uint32_t sequence; uint16_t music=NoClip; };
QueueHandle_t queue;
esp_codec_dev_handle_t codec;
esp_codec_dev_handle_t mic;
i2s_chan_handle_t rx;
const audio_codec_data_if_t *dataIf;
std::atomic<uint32_t> requested{0}, completed{0};
std::atomic<int> level{2};
std::atomic<bool> ok{false};
uint8_t *musicData;

bool loadMusic() {
    const auto *musicPartition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                              ESP_PARTITION_SUBTYPE_DATA_UNDEFINED,
                                              "music");
    if (!musicPartition) {
        ESP_LOGE("speech", "music partition not found");
        return false;
    }
    if (musicBytes > musicPartition->size) {
        ESP_LOGE("speech", "music needs %u bytes, partition holds %u",
                 unsigned(musicBytes), unsigned(musicPartition->size));
        return false;
    }
    musicData = static_cast<uint8_t *>(
        heap_caps_malloc(musicBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!musicData) {
        ESP_LOGE("speech", "no PSRAM for %u-byte music image", unsigned(musicBytes));
        return false;
    }
    const int64_t started = esp_timer_get_time();
    const esp_err_t err = esp_partition_read(musicPartition, 0, musicData, musicBytes);
    if (err != ESP_OK) {
        ESP_LOGE("speech", "music read failed: %s", esp_err_to_name(err));
        heap_caps_free(musicData);
        musicData = nullptr;
        return false;
    }
    if (esp_rom_crc32_le(0, musicData, musicBytes) != musicCrc) {
        ESP_LOGE("speech", "music image does not match the app; reflash both together");
        heap_caps_free(musicData);
        musicData = nullptr;
        return false;
    }
    ESP_LOGI("speech", "music: verified %u clips, %u bytes in %lld ms",
             unsigned(musicClipCount), unsigned(musicBytes),
             (long long)((esp_timer_get_time() - started) / 1000));
    return true;
}

bool openCodec() {
    esp_codec_dev_sample_info_t fs={.bits_per_sample=16,.channel=1,.channel_mask=0,
                                  .sample_rate=OutputRate,.mclk_multiple=0};
    return esp_codec_dev_open(codec,&fs)==ESP_CODEC_DEV_OK &&
           esp_codec_dev_set_out_vol(codec,100)==ESP_CODEC_DEV_OK;
}

bool startCodec() {
    i2s_chan_handle_t tx = nullptr;
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan.dma_desc_num = DmaBuffers;
    chan.dma_frame_num = Chunk;
    chan.auto_clear = true;
    if (i2s_new_channel(&chan, &tx, &rx) != ESP_OK) return false;
    i2s_std_config_t cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(OutputRate),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {.mclk=PIN_I2S_MCLK, .bclk=PIN_I2S_BCLK, .ws=PIN_I2S_WS,
                     .dout=PIN_I2S_DOUT, .din=PIN_I2S_DIN, .invert_flags={false,false,false}}
    };
    if (i2s_channel_init_std_mode(tx,&cfg) != ESP_OK || i2s_channel_enable(tx) != ESP_OK) return false;
    cfg.slot_cfg=I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_STEREO);
    if(i2s_channel_init_std_mode(rx,&cfg)!=ESP_OK)return false;
    audio_codec_i2s_cfg_t data = {};
    data.port=I2S_NUM_0; data.tx_handle=tx; data.rx_handle=rx;
    dataIf = audio_codec_new_i2s_data(&data);
    audio_codec_i2c_cfg_t ctrl = {};
    ctrl.port=0; ctrl.addr=ES8311_CODEC_DEFAULT_ADDR; ctrl.bus_handle=board_i2c();
    const auto *ctrlIf = audio_codec_new_i2c_ctrl(&ctrl);
    if (!dataIf || !ctrlIf) return false;
    es8311_codec_cfg_t es{};
    es.ctrl_if=ctrlIf; es.gpio_if=audio_codec_new_gpio();
    es.codec_mode=ESP_CODEC_DEV_WORK_MODE_DAC; es.pa_pin=PIN_PA_EN; es.use_mclk=true;
    es.hw_gain.pa_voltage=5.0f; es.hw_gain.codec_dac_voltage=3.3f;
    const auto *codecIf=es8311_codec_new(&es);
    if (!codecIf) return false;
    esp_codec_dev_cfg_t dev={.dev_type=ESP_CODEC_DEV_TYPE_OUT,.codec_if=codecIf,.data_if=dataIf};
    codec=esp_codec_dev_new(&dev);
    return codec && openCodec();
}
void task(void *) {
    Command current{};
    int segment=0, drain=0;
    size_t position=0;
    size_t musicPosition=0, musicLength=0;
    int musicFade=0;
    int16_t out[Chunk];
    for (;;) {
        Command next;
        const bool idle=completed.load()==requested.load();
        if (xQueueReceive(queue,&next,idle&&!musicLength?portMAX_DELAY:0)==pdTRUE) {
            if (next.music!=current.music) {
                musicPosition=0;
                musicFade=0;
                musicLength=(next.music<musicClipCount&&musicData)
                    ? outputSamples(musicClips[next.music]) : 0;
            }
            current=next; segment=0; position=0; drain=0;
        }
        std::memset(out,0,sizeof(out));
        const bool draining=segment>=current.plan.count;
        const int gains[]={0,6500,14000,24000};
        const int gain=gains[level.load()];
        for(int i=0;i<Chunk && segment<current.plan.count;++i) {
            const auto &item=current.plan.items[segment];
            size_t total;
            if(item.clip==NoClip) total=size_t(item.gapMs)*OutputRate/1000;
            else {
                if(item.clip>=clipCount) { ok=false; total=0; }
                else {
                    const auto &c=clips[item.clip];
                    const auto *source=c.inMusicPartition?musicData:assets;
                    total=source?outputSamples(c):0;
                    if(position<total)out[i]=decodeSample(c,source,position);
                }
            }
            if(++position>=total) {++segment;position=0;}
        }
        if(musicLength) {
            const auto &music=musicClips[current.music];
            for(int i=0;i<Chunk;++i) {
                const int sample=decodeSample(music,musicData,musicPosition);
                if(++musicPosition==musicLength)musicPosition=0;
                if(musicFade<MusicFade)++musicFade;
                const int backing=sample*musicFade/MusicFade;
                const int mixed=std::clamp(int(out[i])+backing,-32768,32767);
                out[i]=mixed*gain/32768;
            }
        } else {
            for(auto &sample:out)sample=int32_t(sample)*gain/32768;
        }
        if(esp_codec_dev_write(codec,out,sizeof(out))!=ESP_CODEC_DEV_OK) {
            ok=false;
            musicLength=0;
            completed=current.sequence;
            ESP_LOGE("speech","codec write failed");
            vTaskDelay(pdMS_TO_TICKS(20));
        } else if(draining && drain<=DmaBuffers && ++drain==DmaBuffers+1) {
            // More than the complete DMA ring of silence has been written with
            // blocking writes: all preceding speech has now left the DMA ring.
            // Completion never means merely 'source decoded'. Auto-clear keeps
            // the I2S output silent while this task blocks waiting for a command.
            completed=current.sequence;
        }
    }
}
}
bool init() {
    if(!startCodec())return false;
    if(!loadMusic())ESP_LOGW("speech","continuing without arcade music and announcements");
    queue=xQueueCreate(1,sizeof(Command));
    if(!queue)return false;
    ok=true;
    if(xTaskCreatePinnedToCore(task,"speech",6144,nullptr,configMAX_PRIORITIES-5,nullptr,0)!=pdPASS) {
        ok=false; return false;
    }
    return true;
}
void submit(const Plan &plan, uint16_t music) {
    if(!ok.load()||!queue)return;
    const uint32_t sequence=requested.fetch_add(1)+1;
    const Command cmd{plan,sequence,music};
    xQueueOverwrite(queue,&cmd); // newest interaction supersedes an obsolete plan
}
bool busy(){return requested.load()!=completed.load();}
bool healthy(){return ok.load();}
void volume(int v){level=std::max(0,std::min(v,3));}
bool beginRecording() {
    if(!healthy()||busy())return false;
    if(!mic) {
        audio_codec_i2c_cfg_t ctrl{};
        ctrl.addr=ES7210_CODEC_DEFAULT_ADDR;
        ctrl.bus_handle=board_i2c();
        es7210_codec_cfg_t adc{};
        adc.ctrl_if=audio_codec_new_i2c_ctrl(&ctrl);
        adc.mic_selected=ES7210_SEL_MIC1|ES7210_SEL_MIC2;
        if(!adc.ctrl_if)return false;
        const auto *driver=es7210_codec_new(&adc);
        if(!driver) {
            audio_codec_delete_ctrl_if(adc.ctrl_if);
            return false;
        }
        esp_codec_dev_cfg_t dev={.dev_type=ESP_CODEC_DEV_TYPE_IN,.codec_if=driver,.data_if=dataIf};
        mic=esp_codec_dev_new(&dev);
        if(!mic) {
            audio_codec_delete_codec_if(driver);
            audio_codec_delete_ctrl_if(adc.ctrl_if);
            return false;
        }
    }
    esp_codec_dev_close(codec);
    esp_codec_dev_sample_info_t fs={.bits_per_sample=16,.channel=2,.channel_mask=0,
                                   .sample_rate=16000,.mclk_multiple=0};
    if(esp_codec_dev_open(mic,&fs)==ESP_CODEC_DEV_OK&&
       esp_codec_dev_set_in_gain(mic,30)==ESP_CODEC_DEV_OK)return true;
    endRecording();
    return false;
}
bool readMicrophone(int16_t *mono,size_t count) {
    int16_t stereo[640];
    if(count>320)return false;
    size_t bytes=0;
    if(i2s_channel_read(rx,stereo,4*count,&bytes,150)!=ESP_OK||bytes!=4*count)return false;
    for(size_t i=0;i<count;++i)mono[i]=int16_t((int(stereo[2*i])+stereo[2*i+1])/2);
    return true;
}
bool endRecording() {
    esp_codec_dev_close(mic);
    if(!openCodec())ok=false;
    return healthy();
}
bool writeVoice(const int16_t *pcm,size_t count) {
    if(count>Chunk||busy()||!healthy())return false;
    const int gains[]={0,6500,14000,24000};
    int16_t out[Chunk]{};
    const int gain=gains[level.load()];
    for(size_t i=0;i<count;++i)out[i]=int32_t(pcm[i])*gain/32768;
    return esp_codec_dev_write(codec,out,sizeof(out))==ESP_CODEC_DEV_OK;
}
void sleep(bool sleeping) {
    if(sleeping) {
        gpio_set_level(PIN_PA_EN,0);
        // The worker is idle once the empty plan has finished. Don't close
        // the codec if a timed-out drain could still be writing to I2S.
        if(codec&&!busy())esp_codec_dev_close(codec);
        else if(busy())ESP_LOGW("speech","audio drain timed out");
        return;
    }
    if(!healthy())return;
    if(!openCodec()) {
        esp_codec_dev_close(codec);
        gpio_set_level(PIN_PA_EN,0);
        ok=false;
        ESP_LOGE("speech","could not resume audio");
        return;
    }
    gpio_set_level(PIN_PA_EN,1);
}
}
