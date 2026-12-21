#include "assistant.h"
#include "voice_turn.h"
#include "board/board.h"
#include "speech.h"
#include "audio_decode.h"
#include "gemini.h"
#include "seaside.h"
#include "esp_crt_bundle.h"
#include "es7210_adc.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_websocket_client.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "mbedtls/platform_util.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>

namespace kt::assistant {
namespace {
constexpr char Tag[]="voice";
constexpr size_t Samples=16000*VoiceTurn::MaxSeconds;
constexpr int64_t VoiceKeepAliveMs=2*60*1000;
enum class Phase { Starting, Listening, Recording, Wifi, Connecting, Thinking, Speaking, Closing, Done };
int64_t now(){return esp_timer_get_time()/1000;}
void pause(){vTaskDelay(pdMS_TO_TICKS(10));}
bool pressed(){return (buttons_read()&BTN_PWR)!=0;}

struct Credentials {
    char ssid[33]{},password[65]{},key[641]{};
    ~Credentials(){mbedtls_platform_zeroize(this,sizeof(*this));}
    bool load() {
        static bool initialized=false;
        if(!initialized)initialized=nvs_flash_init_partition("voice")==ESP_OK;
        nvs_handle_t h;
        if(!initialized||nvs_open_from_partition("voice","gemini",NVS_READONLY,&h)!=ESP_OK)return false;
        auto read=[&](const char *name,auto &out){
            size_t len=sizeof(out);
            return nvs_get_str(h,name,out,&len)==ESP_OK;
        };
        bool valid=read("ssid",ssid)&&read("password",password)&&read("key",key)&&
                   ssid[0]&&key[0]&&!strpbrk(key,"\r\n");
        nvs_close(h);
        return valid;
    }
};

std::atomic<bool> online{false};
std::atomic<uint32_t> keepAliveUntil{0};
// Owned by the UI except while it has handed control to the modal voice task.
bool wifiStarted=false,menuVisible=false;
void stopWifi() {
    keepAliveUntil=0;
    if(!wifiStarted)return;
    esp_wifi_stop();
    esp_wifi_deinit();
    wifiStarted=false;
    online=false;
}
bool keepAliveExpired() {
    const uint32_t deadline=keepAliveUntil.load();
    return deadline&&int32_t(uint32_t(now())-deadline)>=0;
}
void linkEvent(void *,esp_event_base_t base,int32_t id,void *) {
    online=base==IP_EVENT&&id==IP_EVENT_STA_GOT_IP;
}
bool networkInit() {
    static esp_netif_t *station=nullptr;
    static bool registered=false;
    if(!station) {
        if(esp_netif_init()!=ESP_OK)return false;
        const auto result=esp_event_loop_create_default();
        if(result!=ESP_OK&&result!=ESP_ERR_INVALID_STATE)return false;
        station=esp_netif_create_default_wifi_sta();
        if(!station)return false;
    }
    if(!registered) {
        if(esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,linkEvent,nullptr)!=ESP_OK||
           esp_event_handler_register(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,linkEvent,nullptr)!=ESP_OK)return false;
        registered=true;
    }
    return true;
}

struct Session {
    const char *word=nullptr;
    std::atomic<uint32_t> pressedAt{0};
    uint32_t heldMs() const {return uint32_t(now())-pressedAt.load();}
    std::atomic<Phase> phase{Phase::Starting};
    std::atomic<bool> cancel{false};
    std::atomic<int> strength{0},remaining{0},limit{0};
    gemini::Reply reply{};
    esp_websocket_client_handle_t socket=nullptr;
    int16_t *question=nullptr;
    char *message=nullptr;
    size_t recorded=0,firstSample=0;
    bool completedTurn=false;

    bool stopped() const {return cancel.load()||reply.error.load();}
    bool fail(const char *msg){reply.fail(msg);return false;}
    template<class Predicate> bool wait(Predicate ready,int ms,const char *error) {
        const auto deadline=now()+ms;
        while(!stopped()&&!ready()) {
            if(now()>=deadline)return fail(error);
            pause();
        }
        return !stopped();
    }
    bool connectWifi(const Credentials &credentials) {
        keepAliveUntil=0;
        if(wifiStarted)return true;
        if(!networkInit())return fail("WIFI FOUT");
        wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();
        init.nvs_enable=0;
        if(esp_wifi_init(&init)!=ESP_OK)return fail("WIFI FOUT");
        wifiStarted=true;
        online=false;
        wifi_config_t config{};
        memcpy(config.sta.ssid,credentials.ssid,strlen(credentials.ssid));
        memcpy(config.sta.password,credentials.password,strlen(credentials.password));
        config.sta.failure_retry_cnt=2;
        config.sta.scan_method=WIFI_ALL_CHANNEL_SCAN;
        const bool ok=esp_wifi_set_storage(WIFI_STORAGE_RAM)==ESP_OK&&
            esp_wifi_set_mode(WIFI_MODE_STA)==ESP_OK&&esp_wifi_set_config(WIFI_IF_STA,&config)==ESP_OK&&
            esp_wifi_start()==ESP_OK&&esp_wifi_connect()==ESP_OK;
        mbedtls_platform_zeroize(&config,sizeof(config));
        if(!ok)stopWifi();
        return ok||fail("WIFI FOUT");
    }
    bool syncTime() {
        if(time(nullptr)>1704067200)return true;
        esp_sntp_config_t config=ESP_NETIF_SNTP_DEFAULT_CONFIG("time.google.com");
        if(esp_netif_sntp_init(&config)!=ESP_OK)return fail("KLOK FOUT");
        const bool synced=wait([]{return time(nullptr)>1704067200;},12000,"GEEN TIJDSIGNAAL");
        esp_netif_sntp_deinit();
        return synced;
    }
    static void event(void *arg,esp_event_base_t,int32_t id,void *raw) {
        auto &s=*static_cast<Session *>(arg);
        if(s.phase==Phase::Closing||s.stopped())return;
        const auto *e=static_cast<esp_websocket_event_data_t *>(raw);
        if(id==WEBSOCKET_EVENT_DATA&&e&&e->op_code<=2) {
            s.reply.receive(e->data_ptr,e->data_len,e->fin&&e->payload_offset+e->data_len==e->payload_len);
        } else if(id==WEBSOCKET_EVENT_ERROR||id==WEBSOCKET_EVENT_DISCONNECTED||id==WEBSOCKET_EVENT_CLOSED) {
            const int http=e?e->error_handle.esp_ws_handshake_status_code:0;
            const int close=e?e->close_status_code:0;
            ESP_LOGW(Tag,"Gemini disconnected (HTTP %d, WS %d)",http,close);
            if(!s.reply.complete)s.fail(http==429||close==1013?"LIMIET BEREIKT":
                http==401||http==403||close==1008?"CONTROLEER API KEY":"GEEN VERBINDING");
        }
    }
    bool send(const char *json) {
        if(stopped())return false;
        const int length=strlen(json);
        return esp_websocket_client_send_text(socket,json,length,pdMS_TO_TICKS(4000))==length||
               fail("VERZENDEN MISLUKT");
    }
    bool connectGemini(const Credentials &credentials) {
        phase=Phase::Wifi;
        if(!wait([]{return online.load();},14000,"GEEN WIFI")||!syncTime())return false;
        phase=Phase::Connecting;
        // The transport can log the entire upgrade request on a write failure.
        esp_log_level_set("transport_ws",ESP_LOG_NONE);
        char header[672];
        snprintf(header,sizeof(header),"x-goog-api-key: %s\r\n",credentials.key);
        esp_websocket_client_config_t cfg{};
        cfg.uri=gemini::Endpoint;
        cfg.headers=header;
        cfg.crt_bundle_attach=esp_crt_bundle_attach;
        cfg.disable_auto_reconnect=true;
        cfg.network_timeout_ms=6000;
        cfg.buffer_size=8192;
        cfg.task_stack=10240;
        socket=esp_websocket_client_init(&cfg);
        mbedtls_platform_zeroize(header,sizeof(header));
        if(!socket||esp_websocket_register_events(socket,WEBSOCKET_EVENT_ANY,event,this)!=ESP_OK||
           esp_websocket_client_start(socket)!=ESP_OK)return fail("GEMINI FOUT");
        if(!wait([&]{return esp_websocket_client_is_connected(socket);},12000,"GEEN VERBINDING"))return false;
        if(!gemini::setup(message,gemini::MessageBytes,word))return fail("GEEN GEHEUGEN");
        return send(message)&&wait([&]{return reply.ready.load();},10000,"GEMINI TIMEOUT");
    }
    bool record() {
        if(stopped())return false;
        if(!speech::beginRecording())return fail("MICROFOON FOUT");
        recorded=0;
        VoiceTurn turn(completedTurn);
        strength=0;
        remaining=turn.remaining();
        limit=turn.limit();
        phase=Phase::Starting;
        while(!stopped()&&recorded+VoiceTurn::Frame<=Samples) {
            auto *block=question+recorded;
            if(!speech::readMicrophone(block,VoiceTurn::Frame)){fail("MICROFOON FOUT");break;}
            int level=0;
            for(int i=0;i<VoiceTurn::Frame;++i)level=std::max(level,std::abs(int(block[i])));
            strength=std::min(100,level/100);
            recorded+=VoiceTurn::Frame;
            if(turn.finished(block))break;
            if(turn.frames==VoiceTurn::CalibrationFrames)phase=Phase::Listening;
            limit=turn.limit();
            remaining=turn.remaining();
            if(turn.speaking)phase=Phase::Recording;
        }
        phase=Phase::Thinking;
        if(!speech::endRecording())return fail("AUDIOFOUT");
        if(stopped()||!turn.speaking)return false;
        firstSample=turn.first*VoiceTurn::Frame;
        recorded-=std::max(0,turn.quiet-10)*VoiceTurn::Frame;
        return true;
    }
    bool ask() {
        reply.bytes=0;
        reply.complete=false;
        if(!send(gemini::Start))return false;
        const auto *pcm=reinterpret_cast<const uint8_t *>(question);
        for(size_t offset=firstSample*2;offset<recorded*2;offset+=gemini::AudioBytes) {
            const size_t count=std::min(gemini::AudioBytes,recorded*2-offset);
            if(!gemini::audio(message,gemini::MessageBytes,pcm+offset,count))return fail("AUDIOFOUT");
            if(!send(message))return false;
        }
        return send(gemini::End);
    }
    bool play() {
        // Reuse the game's phase-continuous resampler. Keep a short jitter buffer
        // and never interpolate past the last published sample.
        size_t position=0;
        auto deadline=now()+20000;
        int16_t block[220];
        while(!stopped()) {
            const bool done=reply.complete.load();
            const auto bytes=reply.bytes.load();
            if(done&&!bytes)return fail("GEEN ANTWOORD");
            const Clip clip{0,uint32_t(bytes),24000,Encoding::Pcm16};
            const size_t samples=outputSamples(clip);
            if(done&&position==samples)break;
            if(!done&&samples<position+(position?222:3300)) {
                if(now()>deadline)return fail("GEMINI TIMEOUT");
                pause();continue;
            }
            phase=Phase::Speaking;
            const auto count=std::min<size_t>(220,samples-position);
            int peak=0;
            for(size_t i=0;i<count;++i) {
                block[i]=decodeSample(clip,reply.pcm,position++);
                peak=std::max(peak,std::abs(int(block[i])));
            }
            strength=std::min(100,peak/100);
            if(!speech::writeVoice(block,count))return fail("AUDIOFOUT");
            deadline=now()+12000;
        }
        if(position)for(int i=0;i<5;++i)speech::writeVoice(nullptr,0);
        return !stopped();
    }
    void converse() {
        Credentials credentials;
        if(!credentials.load()){fail("USB SETUP NODIG");return;}
        if(!wait([]{return !speech::busy();},1000,"AUDIOFOUT"))return;
        question=static_cast<int16_t *>(heap_caps_malloc(Samples*2,MALLOC_CAP_SPIRAM));
        reply.frame=static_cast<char *>(heap_caps_malloc(gemini::FrameBytes+1,MALLOC_CAP_SPIRAM));
        reply.pcm=static_cast<uint8_t *>(heap_caps_malloc(gemini::ReplyBytes,MALLOC_CAP_SPIRAM));
        message=static_cast<char *>(heap_caps_malloc(gemini::MessageBytes,MALLOC_CAP_SPIRAM));
        if(!question||!reply.frame||!reply.pcm||!message){fail("GEEN GEHEUGEN");return;}
        if(!connectWifi(credentials))return;
        for(int i=0;i<5&&record();++i) {
            if(!socket&&!connectGemini(credentials))return;
            if(!ask()||!play())return;
            completedTurn=true;
            if(!esp_websocket_client_is_connected(socket))return;
        }
    }
    static void worker(void *arg) {
        auto &s=*static_cast<Session *>(arg);
        s.converse();
        s.phase=Phase::Closing;
        if(s.socket) {
            if(esp_websocket_client_is_connected(s.socket))
                esp_websocket_client_close(s.socket,pdMS_TO_TICKS(600));
            esp_websocket_client_destroy(s.socket);
        }
        if(!menuVisible) {
            if(wifiStarted&&s.completedTurn&&!s.cancel.load()&&!s.reply.error.load()) {
                keepAliveUntil=uint32_t(now()+VoiceKeepAliveMs);
                ESP_LOGI(Tag,"Wi-Fi keep-alive: %d seconds",int(VoiceKeepAliveMs/1000));
            } else {
                stopWifi();
            }
        }
        if(s.question)mbedtls_platform_zeroize(s.question,Samples*2);
        if(s.reply.pcm)mbedtls_platform_zeroize(s.reply.pcm,gemini::ReplyBytes);
        heap_caps_free(s.question);
        heap_caps_free(s.reply.frame);
        heap_caps_free(s.reply.pcm);
        heap_caps_free(s.message);
        s.phase=Phase::Done;
        vTaskDelete(nullptr);
    }
};

void draw(wc::Gfx &g,const Session &s,const char *error) {
    using namespace seaside;
    constexpr int BrandY=52,OrbY=180,TitleY=304,ActionY=352;
    constexpr int RingRadius=96,RingSegments=24;
    const auto phase=s.phase.load();
    const char *title="EVEN GEDULD",*hint="TIK OM TE STOPPEN";
    const bool listening=phase==Phase::Listening||phase==Phase::Recording;
    auto color=glass;
    if(error) {
        color=coral;
        title=error;
        hint="TIK OM TERUG TE GAAN";
    } else if(pressed()&&(listening||s.heldMs()>6200)) {
        title="LAAT NU LOS";
        hint="BOVENSTE KNOP";
        color=coral;
    } else if(s.cancel) {
        title="STOPPEN";
        hint="";
    } else switch(phase) {
        case Phase::Listening:
        case Phase::Recording:
            title=phase==Phase::Recording?"IK LUISTER":"SPREEK NU";
            color=coral;
            break;
        case Phase::Thinking:title="EVEN DENKEN";color=sun;break;
        case Phase::Speaking:title="LUISTER";break;
        default:break;
    }
    int activeSegments=0;
    if(!error&&!s.cancel) {
        if(listening) {
            const int total=s.limit.load();
            activeSegments=std::clamp((s.remaining.load()*RingSegments+total-1)/total,0,RingSegments);
        } else if(phase==Phase::Thinking||phase==Phase::Speaking)activeSegments=RingSegments;
    }
    const auto progressRing=[&] {
        for(int i=0;i<RingSegments;++i) {
            const float angle=6.28318530718f*float(i)/float(RingSegments)-1.57079632679f;
            const int x=233+int(std::cos(angle)*RingRadius);
            const int y=OrbY+int(std::sin(angle)*RingRadius);
            g.fillCircle(x,y,5,i<activeSegments?color:seam);
        }
    };
    const auto capsule=[&](int cx,int cy,int w,int h,wc::Color fill) {
        const int r=h/2;
        g.fillRect(cx-w/2+r,cy-r,w-2*r,h,fill);
        g.fillCircle(cx-w/2+r,cy,r,fill);
        g.fillCircle(cx+w/2-r,cy,r,fill);
    };
    g.clear(sand);
    g.textCentered(233,BrandY,"GEMINI",focus,2,true);
    progressRing();
    const bool active=phase==Phase::Starting||phase==Phase::Wifi||
        phase==Phase::Connecting||listening||
        phase==Phase::Thinking||phase==Phase::Speaking;
    const bool flash=active&&!error&&!s.cancel&&(now()/250)%2==0;
    const bool solid=error||listening;
    g.fillCircle(233,OrbY,78,cream);
    // Pulse the indicator instead of exposing connection-status messages.
    g.fillCircle(233,OrbY,66,solid||flash?color:cream);
    if(error)g.textCentered(233,OrbY,"!",ink,9,true);
    else {
        const bool voice=listening||phase==Phase::Speaking;
        const int center=voice?12+s.strength/3:25;
        for(int i=-3;i<=3;++i) {
            const int h=6+center*(4-std::abs(i))/4;
            const int x=233+i*15;
            g.fillRect(x-4,OrbY-h,9,2*h,ink);
            g.fillCircle(x,OrbY-h,4,ink);g.fillCircle(x,OrbY+h,4,ink);
        }
    }
    g.textCentered(233,TitleY,title,error?seaside::error:ink,strlen(title)>14?3:4,true);
    if(hint[0]) {
        const int width=std::clamp(wc::Gfx::textWidth(hint,2,true)+32,120,340);
        capsule(233,ActionY,width,40,error?seaside::error:color);
        g.textCentered(233,ActionY,hint,error?cream:ink,2,true);
    }
}
}

void powerOffWifi() {
    menuVisible=false;
    stopWifi();
}

void checkSetup() {
    Credentials credentials;
    const auto probe=i2c_master_probe(board_i2c(),ES7210_CODEC_DEFAULT_ADDR>>1,100);
    ESP_LOGI(Tag,"ES7210: %s; Gemini: %s",esp_err_to_name(probe),
             credentials.load()?"configured":"USB setup needed");
}

bool settingsWifi(bool visible) {
    static int64_t retryAt=0;
    if(!visible) {
        const bool leaveSettings=menuVisible;
        menuVisible=false;
        if(leaveSettings)stopWifi();
        else if(keepAliveExpired()) {
            ESP_LOGI(Tag,"Wi-Fi keep-alive expired");
            stopWifi();
        }
        return false;
    }
    if(!menuVisible) {
        menuVisible=true;
        keepAliveUntil=0;
        Credentials credentials;
        Session station;
        if(credentials.load())station.connectWifi(credentials);
        retryAt=now()+15000;
    }
    if(wifiStarted&&!online&&now()>=retryAt) {
        esp_wifi_connect();
        retryAt=now()+15000;
    }
    return online.load();
}

void run(wc::Gfx &gfx,Display &display,const Model &model,int64_t pressedAt) {
    Session session;
    session.pressedAt=pressedAt;
    if(model.screen==Screen::Play&&model.mode!=Mode::Listen)session.word=model.current().text;
    if(model.muted||!speech::healthy()) {
        session.fail(model.muted?"ZET GELUID AAN":"AUDIOFOUT");
        session.phase=Phase::Done;
        if(!menuVisible)stopWifi();
    } else {
        speech::submit(Plan{});
        if(xTaskCreate(Session::worker,"gemini",12288,&session,5,nullptr)!=pdPASS) {
            session.fail("GEEN GEHEUGEN");
            session.phase=Phase::Done;
            if(!menuVisible)stopWifi();
        }
    }
    int64_t nextDraw=0,dismissAt=0;
    bool down=false;
    while(true) {
        const auto phase=session.phase.load();
        const char *error=session.reply.error.load();
        if(phase==Phase::Done) {
            if(!error||session.cancel)break;
            if(!dismissAt) {
                dismissAt=now()+4500;
                nextDraw=0;
                ESP_LOGW(Tag,"%s",error);
            }
            if(now()>=dismissAt)break;
        }
        if(buttons_read()&BTN_BOOT)session.cancel=true;
        if(touch_irq_pending()||down) {
            touch_point_t point{};
            if(touch_read(&point)==ESP_OK) {
                if(point.down&&!down) {
                    session.cancel=true;
                }
                down=point.down;
            }
        }
        if(now()>=nextDraw) {
            draw(gfx,session,error);
            display.present(gfx);
            nextDraw=now()+55;
        }
        pause();
    }
}
}
