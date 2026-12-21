#include "arcade.h"
#include "assistant.h"
#include "arcade_art.h"
#include "board/board.h"
#include "content.h"
#include "display.h"
#include "maze.h"
#include "model.h"
#include "speech.h"
#include "ui.h"
#include "image_cache.h"
#include "driver/rtc_io.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_rom_crc.h"
#include "esp_random.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <optional>

namespace kt { const uint8_t *assets=nullptr; }

namespace {
using namespace kt;
constexpr char Tag[]="klanktuin";
constexpr uint8_t BrightnessLevels[]={10,30,55,85};
constexpr int64_t PracticeIdleMs=30000;
constexpr int64_t DimAfterMs=110000,SleepAfterMs=120000;
constexpr int64_t BatteryRefreshMs=10000;
constexpr int64_t PowerRefreshMs=250;
constexpr int64_t PickerPressMs=80;
constexpr int64_t PickerReleaseMs=90;
constexpr int64_t BreakIntroMs=3000;
constexpr int64_t BreakFadeMs=300;
enum class EventType { Tap, Press, Release, Back, Menu, Cycle, Sleep, Voice };
struct Event { EventType type; int x=0,y=0; int64_t beganAt=0,endedAt=0; };
enum class TouchMode { Tap, Press, Hold, EchoPad, Picker };
struct PickerFeedback {
    std::optional<ArcadeGame> pressed;
    bool released=false, launch=false;
    int64_t pressedUntil=0, launchAt=0;
};
QueueHandle_t events;
std::atomic<bool> inputPaused{false}, inputIdle{false};
std::atomic<TouchMode> touchMode{TouchMode::Tap};
int64_t nowMs(){return esp_timer_get_time()/1000;}

void send(Event e){if(xQueueSend(events,&e,0)!=pdTRUE)ESP_LOGW(Tag,"input queue full");}
void inputTask(void *) {
    // Sample the current levels so a key held during startup isn't a new press.
    uint32_t previousButtons=buttons_read();
    bool down=false;
    TouchMode contactMode=TouchMode::Tap;
    int x=0,y=0,startX=0,startY=0;
    int64_t touchAt=0,powerEdge=0,bootEdge=0,powerDown=0;
    for(;;) {
        if(inputPaused.load()) {
            down=false;powerDown=0;
            inputIdle=true;vTaskDelay(pdMS_TO_TICKS(20));continue;
        }
        if(inputIdle.exchange(false))previousButtons=buttons_read();
        const int64_t now=nowMs();
        const auto mode=touchMode.load();
        const bool pickerContact=(down?contactMode:mode)==TouchMode::Picker;
        // The picker follows touch reports, not empty reads between interrupts.
        if(touch_irq_pending()||(down&&!pickerContact)) {
            touch_point_t point{};
            if(touch_read(&point)==ESP_OK) {
                if(point.down) {
                    x=point.x;y=point.y;
                    if(!down) {
                        startX=x;startY=y;touchAt=now;
                        contactMode=mode;
                        // Cards sink under the finger; the tap itself still lands on release.
                        send({EventType::Press,x,y,touchAt});
                    }
                } else if(down) {
                    const int dx=x-startX,dy=y-startY;
                    const bool swipe=std::abs(dx)>75&&std::abs(dx)>std::abs(dy)*2;
                    const bool stayedNearStart=std::abs(dx)<28&&std::abs(dy)<28;
                    if(swipe&&dx>0)send({EventType::Back,x,y,touchAt});
                    else if(contactMode==TouchMode::Hold)send({EventType::Release,x,y,touchAt,now});
                    else if(contactMode==TouchMode::EchoPad) {
                        send({stayedNearStart?EventType::Tap:EventType::Release,startX,startY,touchAt,now});
                    } else if(contactMode==TouchMode::Picker) {
                        send({stayedNearStart?EventType::Tap:EventType::Release,x,y,touchAt,now});
                    }
                    else if(swipe)send({EventType::Menu,x,y,touchAt});
                    else if(stayedNearStart&&now-touchAt<1500)
                        send({EventType::Tap,x,y,touchAt});
                    else send({EventType::Release,x,y,touchAt,now});
                }
                down=point.down;
            }
        }
        const uint32_t buttons=buttons_read();
        const uint32_t changed=buttons^previousButtons;
        if((changed&BTN_PWR)&&now-powerEdge>=60) {
            powerEdge=now;
            previousButtons^=BTN_PWR;
            if(buttons&BTN_PWR)powerDown=now;
            else if(powerDown) {
                send({EventType::Cycle});
                powerDown=0;
            }
        }
        if(powerDown&&now-powerDown>=500&&(buttons&BTN_PWR)) {
            send({EventType::Voice,0,0,powerDown});
            powerDown=0;
        }
        if((changed&BTN_BOOT)&&now-bootEdge>=60) {
            bootEdge=now;
            previousButtons^=BTN_BOOT;
            if(buttons&BTN_BOOT)send({EventType::Sleep});
        }
        vTaskDelay(pdMS_TO_TICKS(pickerContact?4:down?8:12));
    }
}
void loadSettings(Settings &s,SessionTiming &timing) {
    nvs_handle_t h;
    if(nvs_open("klanktuin",NVS_READONLY,&h)!=ESP_OK)return;
    uint8_t value;
    if(nvs_get_u8(h,"volume",&value)==ESP_OK&&value<4)s.volume=value;
    if(nvs_get_u8(h,"brightness",&value)==ESP_OK&&value<4)s.brightness=value;
    if(nvs_get_u8(h,"practice_time",&value)==ESP_OK&&value<uint8_t(Duration::Count))
        timing.practice=static_cast<Duration>(value);
    if(nvs_get_u8(h,"break_time",&value)==ESP_OK&&value<uint8_t(Duration::Count))
        timing.arcadeBreak=static_cast<Duration>(value);
    nvs_close(h);
}
void saveSettings(const Settings &s,const SessionTiming &timing) {
    nvs_handle_t h;
    if(nvs_open("klanktuin",NVS_READWRITE,&h)!=ESP_OK)return;
    nvs_set_u8(h,"version",1);
    nvs_set_u8(h,"volume",s.volume);
    nvs_set_u8(h,"brightness",s.brightness);
    nvs_set_u8(h,"practice_time",uint8_t(timing.practice));
    nvs_set_u8(h,"break_time",uint8_t(timing.arcadeBreak));
    const auto err=nvs_commit(h);
    if(err!=ESP_OK)ESP_LOGE(Tag,"settings save: %s",esp_err_to_name(err));
    nvs_close(h);
}
constexpr const char *ReviewKeys[]={"review_l1","review_r1","review_b1"};
constexpr Mode ReviewModes[]={Mode::Listen,Mode::Read,Mode::Build};
void loadReview(Model &model) {
    nvs_handle_t h;
    if(nvs_open("klanktuin",NVS_READONLY,&h)!=ESP_OK)return;
    for (Mode mode : ReviewModes) {
        auto data=model.reviewData(mode);
        size_t size=data.size();
        if(nvs_get_blob(h,ReviewKeys[int(mode)],data.data(),&size)==ESP_OK&&size==data.size())
            model.restoreReview(mode,data);
    }
    nvs_close(h);
}
bool reviewNeedsSave(const Model &model) {
    return model.reviewDirty(Mode::Listen)||model.reviewDirty(Mode::Read)||model.reviewDirty(Mode::Build);
}
void saveReview(Model &model) {
    if(!reviewNeedsSave(model))return;
    nvs_handle_t h;
    auto err=nvs_open("klanktuin",NVS_READWRITE,&h);
    if(err==ESP_OK) {
        for (Mode mode : ReviewModes) {
            if(!model.reviewDirty(mode))continue;
            const auto data=model.reviewData(mode);
            err=nvs_set_blob(h,ReviewKeys[int(mode)],data.data(),data.size());
            if(err!=ESP_OK)break;
        }
        if(err==ESP_OK)err=nvs_commit(h);
        nvs_close(h);
    }
    if(err==ESP_OK) {
        for (Mode mode : ReviewModes) model.markReviewSaved(mode);
    } else {
        ESP_LOGE(Tag,"practice review save: %s",esp_err_to_name(err));
    }
}
uint32_t loadMazeBest() {
    nvs_handle_t h;
    uint32_t best=0;
    if(nvs_open("klanktuin",NVS_READONLY,&h)==ESP_OK) {
        nvs_get_u32(h,"maze_best",&best);
        nvs_close(h);
    }
    return best;
}
void saveMazeBest(uint32_t best) {
    nvs_handle_t h;
    auto err=nvs_open("klanktuin",NVS_READWRITE,&h);
    if(err==ESP_OK) {
        err=nvs_set_u32(h,"maze_best",best);
        if(err==ESP_OK)err=nvs_commit(h);
        nvs_close(h);
    }
    if(err!=ESP_OK)ESP_LOGE(Tag,"maze best save: %s",esp_err_to_name(err));
}
bool mapContent() {
    const auto *part=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_ANY,"content");
    if(!part||!assetBytes||assetBytes>part->size) {
        ESP_LOGE(Tag,"content partition missing or too small");
        return false;
    }
    // Keep this mapping for the lifetime of the renderer and audio task.
    esp_partition_mmap_handle_t handle;
    const void *data=nullptr;
    const auto err=esp_partition_mmap(part,0,assetBytes,ESP_PARTITION_MMAP_DATA,&data,&handle);
    if(err!=ESP_OK) {
        ESP_LOGE(Tag,"content mapping failed: %s",esp_err_to_name(err));
        return false;
    }
    const auto *bytes=static_cast<const uint8_t *>(data);
    if(esp_rom_crc32_le(0,bytes,assetBytes)!=assetCrc) {
        esp_partition_munmap(handle);
        ESP_LOGE(Tag,"content does not match app; flash all images together");
        return false;
    }
    assets=bytes;
    ESP_LOGI(Tag,"content: verified %u bytes",unsigned(assetBytes));
    return true;
}
bool contentValid() {
    if(wordCount<2||soundCount<ListenChoiceCount)return false;
    for(size_t i=0;i<clipCount;++i) {
        const auto &c=clips[i];
        const auto size=c.inMusicPartition?musicBytes:assetBytes;
        if(!c.bytes||!c.rate||c.offset>size||c.bytes>size-c.offset)return false;
    }
    auto validImage=[](const Image &im) {
        const size_t n=size_t(im.w)*im.h*(im.mask?1:3);
        return im.w&&im.h&&n<=maxImageBytes&&im.packedBytes&&im.offset<=assetBytes&&im.packedBytes<=assetBytes-im.offset;
    };
    for(size_t i=0;i<wordCount;++i) {
        const auto &w=words[i];
        if(w.length<1||w.length>8||w.picture>=wordCount||(w.clip!=NoClip&&w.clip>=clipCount))return false;
        if(!validImage(pictures[i]))return false;
        for(int j=0;j<w.length;++j)if(w.tiles[j]>=tileCount)return false;
    }
    for(size_t i=0;i<tileCount;++i) {
        if(tileSounds[i]>=soundCount)return false;
        for(const auto &im:letters[i])if(!validImage(im))return false;
        for(const auto &im:gameLetters[i])if(!validImage(im))return false;
    }
    for(int i=0;i<CountLabels;++i)if(!validImage(labels[i]))return false;
    for(int i=0;i<CountIcons;++i)if(!validImage(icons[i]))return false;
    return true;
}
void waitForButtonRelease(uint32_t mask) {
    int64_t releasedAt=nowMs();
    for(;;) {
        const int64_t now=nowMs();
        if(buttons_read()&mask)releasedAt=now;
        else if(now-releasedAt>=40)return;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
void sleepDevice(Model &m,Display &display) {
    assistant::powerOffWifi();
    const Screen beforeSleep=m.screen;
    const bool keepScreen=beforeSleep==Screen::Menu||beforeSleep==Screen::Timing||
        beforeSleep==Screen::ArcadePicker;
    if(!m.inArcade()&&!keepScreen)m.menu();
    speech::submit(Plan{});
    const int64_t deadline=nowMs()+1000;
    while(speech::busy()&&nowMs()<deadline)vTaskDelay(pdMS_TO_TICKS(10));
    saveReview(m);
    speech::sleep(true);
    inputPaused=true;
    while(!inputIdle.load())vTaskDelay(pdMS_TO_TICKS(5));
    display_sleep(true);
    waitForButtonRelease(BTN_BOOT);
    while(!buttons_read()) {
        // Keep the USB serial connection alive while charging, with the AMOLED off.
        if(pmu_usb_power()) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        if(buttons_read())break;
        ESP_ERROR_CHECK(gpio_wakeup_enable(PIN_KEY_BOOT,GPIO_INTR_LOW_LEVEL));
        ESP_ERROR_CHECK(gpio_wakeup_enable(PIN_KEY_PWR,
            PWR_ACTIVE_LEVEL?GPIO_INTR_HIGH_LEVEL:GPIO_INTR_LOW_LEVEL));
        ESP_ERROR_CHECK(esp_sleep_enable_gpio_wakeup());
        ESP_ERROR_CHECK(esp_sleep_enable_timer_wakeup(300ULL*1000000));
        const int64_t started=nowMs();
        const esp_err_t result=esp_light_sleep_start();
        const auto cause=esp_sleep_get_wakeup_cause();
        gpio_wakeup_disable(PIN_KEY_BOOT);
        gpio_wakeup_disable(PIN_KEY_PWR);
        esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
        ESP_LOGI(Tag,"light sleep: %s; wake %d after %lld ms",
                 esp_err_to_name(result),int(cause),(long long)(nowMs()-started));
        if((result==ESP_OK&&cause==ESP_SLEEP_WAKEUP_GPIO)||buttons_read())break;
        if(pmu_usb_power())continue;
        if(buttons_read())break;

        // After the timer or a failed light sleep, stay off until a button wakes us.
        rtc_gpio_pullup_en(PIN_KEY_BOOT);rtc_gpio_pulldown_dis(PIN_KEY_BOOT);
        // On ESP32-S3, EXT1 uses one trigger level for all pins. PWR uses EXT0.
        ESP_ERROR_CHECK(esp_sleep_enable_ext0_wakeup(PIN_KEY_PWR,PWR_ACTIVE_LEVEL));
        ESP_ERROR_CHECK(esp_sleep_enable_ext1_wakeup_io(1ULL<<PIN_KEY_BOOT,ESP_EXT1_WAKEUP_ANY_LOW));
        ESP_LOGI(Tag,"entering deep sleep");
        esp_deep_sleep_start();
    }
    display_sleep(false);speech::sleep(false);
    waitForButtonRelease(BTN_BOOT|BTN_PWR);
    if(m.inArcade())m.leaveArcade(nowMs());
    else if(beforeSleep==Screen::Choose)m.choose();
    else if(!keepScreen)m.resume(nowMs());
    xQueueReset(events);inputPaused=false;
    display.invalidate();m.dirty=true;
}
void appTask(void *) {
    Settings settings;
    Model model(esp_random());
    loadSettings(settings,model.timing);
    loadReview(model);
    wc::Gfx gfx;
    Display display;
    if(!gfx.init()||!display.init()) {ESP_LOGE(Tag,"display allocation failed");vTaskDelete(nullptr);return;}
    gfx.clear(wc::colors::black);display.present(gfx);
    display_set_brightness(BrightnessLevels[settings.brightness]);
    if(!contentValid()||!mapContent()||!initImageCache()) {
        gfx.clear(seaside::sand);
        gfx.textCentered(233,233,"CONTENT ERROR",seaside::error,3,false);
        display.present(gfx);ESP_LOGE(Tag,"content validation failed");vTaskDelete(nullptr);return;
    }
    settings.audioOk=speech::init();speech::volume(settings.volume);
    assistant::checkSetup();
    model.setMuted(settings.volume==0,nowMs());
    Ui ui(gfx);
    // Keep the maze's small framebuffer patch off the UI task's stack.
    static Maze maze(loadMazeBest());
    Arcade arcade;
    ArcadeGame game=ArcadeGame::Maze;
    PickerFeedback picker;
    events=xQueueCreate(12,sizeof(Event));
    if(!events||xTaskCreatePinnedToCore(inputTask,"touch",4096,nullptr,8,nullptr,0)!=pdPASS) {
        ESP_LOGE(Tag,"input task failed");vTaskDelete(nullptr);return;
    }
    int64_t activity=nowMs(),lastFrame=0,saveAt=0;
    int64_t nextReviewSave=0;
    int64_t lastLoop=activity,screenChangedAt=0,lastGameFrame=0;
    int64_t nextBatteryRead=0,nextPowerRead=0;
    int batteryPercent=-1;
    PowerState power=PowerState::Battery;
    int tiltReadErrors=0;
    uint16_t arcadeMusic=NoClip;
    int introOpacity=-1;
    bool firstGameFrame=false,announcingGame=false;
    bool dimmed=false;
    const auto playAnnouncement=[&](uint16_t clip) {
        if(model.muted||!speech::healthy())return false;
        Plan announcement;
        announcement.clip(clip);
        speech::submit(announcement);
        return true;
    };
    const auto startGame=[&](int64_t now) {
        if(usesTilt(game)&&imu_sleep(false)!=ESP_OK) {
            ESP_LOGW(Tag,"game skipped: could not wake tilt sensor");
            model.leaveArcade(now);
            Plan plan;
            if(model.takePlan(plan))speech::submit(plan);
            touchMode=model.screen==Screen::ArcadePicker?TouchMode::Picker:TouchMode::Tap;
            return;
        }
        model.beginBreak(now);
        const auto seed=esp_random();
        if(game==ArcadeGame::Maze)maze.start(seed);
        arcade.start(game,seed);
        touchMode=game==ArcadeGame::Hoops?TouchMode::Hold:
            game==ArcadeGame::Echo?TouchMode::EchoPad:
            jumpsOnPress(game)?TouchMode::Press:TouchMode::Tap;
        firstGameFrame=true;
        announcingGame=false;
        tiltReadErrors=0;
        screenChangedAt=activity=now;
        lastGameFrame=now-33;
        if(dimmed){display_dim(false);dimmed=false;}
    };
    ESP_LOGI(Tag,"ready: %u words, %u bytes flash content; free internal %u, PSRAM %u",
             unsigned(wordCount),unsigned(assetBytes),unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
             unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
    for(;;) {
        Event event{};
        bool received=xQueueReceive(events,&event,pdMS_TO_TICKS(10))==pdTRUE;
        const int64_t now=nowMs();
        if(model.screen!=Screen::Menu) {
            nextBatteryRead=nextPowerRead=0;
            assistant::settingsWifi(false);
        }
        if(received&&event.beganAt&&event.beganAt<screenChangedAt)received=false;
        if(saveAt&&now>=saveAt&&!speech::busy()){saveSettings(settings,model.timing);saveAt=0;}
        if(now>=nextReviewSave&&reviewNeedsSave(model)&&!speech::busy()) {
            saveReview(model);
            nextReviewSave=now+5000;
        }

        if(received&&event.type==EventType::Voice) {
            if(model.inArcade()||model.screen==Screen::ArcadePicker||model.screen==Screen::Win) {
                event.type=EventType::Cycle;
            } else {
                inputPaused=true;
                while(!inputIdle.load())vTaskDelay(pdMS_TO_TICKS(10));
                if(dimmed){display_dim(false);dimmed=false;}
                model.releaseTap(now);
                assistant::run(gfx,display,model,event.beganAt);
                waitForButtonRelease(BTN_BOOT|BTN_PWR);
                xQueueReset(events);
                inputPaused=false;
                activity=lastLoop=screenChangedAt=nowMs();
                // A conversation shouldn't trigger an immediate BOUW hint.
                model.tick(activity,true);
                model.dirty=true;
                continue;
            }
        }
        if(model.screen==Screen::BreakIntro) {
            const bool sleep=received&&event.type==EventType::Sleep;
            const bool leave=received&&(event.type==EventType::Back||event.type==EventType::Cycle);
            if(sleep||leave) {
                if(sleep) {
                    if(saveAt){saveSettings(settings,model.timing);saveAt=0;}
                    sleepDevice(model,display);
                } else {
                    speech::submit(Plan{});
                    model.leaveArcade(now);
                }
                activity=lastLoop=screenChangedAt=nowMs();
            } else if(now-screenChangedAt>=BreakIntroMs) {
                game=arcade.nextBreakGame();
                startGame(now);
            } else if(now-lastFrame>=33&&(introOpacity<255||model.dirty)) {
                const int opacity=std::min<int64_t>(255,255*(now-screenChangedAt)/BreakFadeMs);
                drawBreakIntro(gfx,opacity);
                model.dirty=!display.present(gfx);
                if(!model.dirty) {
                    if(introOpacity<0)playAnnouncement(breakAnnouncementClip);
                    introOpacity=opacity;
                }
                lastFrame=now;
            }
            continue;
        }

        if(model.inArcade()) {
            const bool timed=model.screen==Screen::Break;
            const bool tilting=usesTilt(game);
            const auto remaining=model.breakRemaining(now);
            if(received)activity=now;
            bool sleep=received&&event.type==EventType::Sleep;
            const bool leave=received&&(event.type==EventType::Back||event.type==EventType::Cycle);
            const bool expired=timed&&remaining==0;
            // Check before input so an expired break can't start another attempt.
            const bool breakDone=expired&&!(game==ArcadeGame::Maze?
                maze.roundInProgress():arcade.roundInProgress());
            if(!breakDone&&!sleep&&!leave&&tiltReadErrors<8) {
                announcingGame=announcingGame&&speech::busy();
                const bool ready=!firstGameFrame&&!announcingGame;
                if(received&&ready&&game!=ArcadeGame::Maze) {
                    if(game==ArcadeGame::Hoops) {
                        if(event.type==EventType::Press)arcade.press(event.beganAt);
                        else if(event.type==EventType::Release)arcade.release(event.endedAt);
                    } else if(game==ArcadeGame::Echo) {
                        if(event.type==EventType::Press)arcade.pressEchoPad(event.x,event.y);
                        else if(event.type==EventType::Tap||event.type==EventType::Release)
                            arcade.releaseEchoPad(event.x,event.y,event.type==EventType::Tap);
                    } else if(event.type==(jumpsOnPress(game)?EventType::Press:EventType::Tap) ||
                        (event.type==EventType::Menu&&game==ArcadeGame::GrandPrix&&arcade.keepAwake()))
                        arcade.tap(event.x,event.y);
                }
                uint16_t clip=NoClip;
                const bool frameDue=now-lastGameFrame>=33;
                const auto previousBest=maze.best();
                if(frameDue&&ready) {
                    const float dt=float(now-lastGameFrame)/1000;
                    imu_sample_t sample{};
                    if(tilting&&(game==ArcadeGame::Maze||arcade.keepAwake())) {
                        const bool read=imu_read(&sample)==ESP_OK;
                        tiltReadErrors=read?0:tiltReadErrors+1;
                        // A watch left tilted on a table shouldn't stay on all night.
                        if(read&&std::max({std::abs(sample.gx),std::abs(sample.gy),std::abs(sample.gz)})>6)
                            activity=now;
                    }
                    if(game==ArcadeGame::Maze) {
                        clip=maze.step(sample.ay,sample.ax,dt);
                    } else if(!tilting||tiltReadErrors==0) {
                        arcade.step(dt,sample.ay,sample.ax);
                    }
                }
                if(frameDue)lastGameFrame=now;
                if(ready&&game!=ArcadeGame::Maze)clip=arcade.takeSound();
                const uint16_t music=model.muted?NoClip:arcade.musicClip();
                if(ready&&(music!=arcadeMusic||(clip!=NoClip&&!model.muted))) {
                    Plan effect;
                    if(!model.muted)effect.clip(clip);
                    speech::submit(effect,music);
                    arcadeMusic=music;
                }
                if(frameDue) {
                    bool presented=false;
                    if(maze.best()!=previousBest)saveMazeBest(maze.best());
                    if(game==ArcadeGame::Maze) {
                        // The maze advances automatically. Don't show a fresh board in overtime.
                        if(!expired||maze.roundInProgress()) {
                            const auto seconds=timed?std::optional{int((remaining+999)/1000)}:std::nullopt;
                            maze.draw(gfx,seconds);
                            presented=display.present(gfx);
                        }
                    } else if(arcade.dirty()&&(!expired||game!=ArcadeGame::Echo||arcade.roundInProgress())) {
                        arcade.draw(gfx,now);
                        presented=display.present(gfx);
                        if(presented)arcade.presented();
                    }
                    if(firstGameFrame&&presented) {
                        const uint16_t names[]={mazeAnnouncementClip,echoAnnouncementClip,hoopsAnnouncementClip,
                                                flappyAnnouncementClip,grandPrixAnnouncementClip,horseAnnouncementClip};
                        firstGameFrame=false;
                        screenChangedAt=nowMs();
                        announcingGame=playAnnouncement(names[static_cast<int>(game)]);
                    }
                }
                if(game!=ArcadeGame::Maze&&arcade.keepAwake())activity=now;
                const bool canIdle=!timed||expired;
                const bool shouldDim=canIdle&&now-activity>DimAfterMs;
                if(shouldDim!=dimmed){display_dim(shouldDim);dimmed=shouldDim;}
                sleep=canIdle&&now-activity>SleepAfterMs;
            }
            if(breakDone||sleep||leave||tiltReadErrors>=8) {
                if(tiltReadErrors>=8)ESP_LOGW(Tag,"game ended: tilt sensor stopped responding");
                if(tilting&&imu_sleep(true)!=ESP_OK)ESP_LOGW(Tag,"could not put tilt sensor to sleep");
                speech::submit(Plan{});
                arcadeMusic=NoClip;
                if(sleep) {
                    if(saveAt){saveSettings(settings,model.timing);saveAt=0;}
                    sleepDevice(model,display);
                } else {
                    model.leaveArcade(now);
                }
                if(dimmed){display_dim(false);dimmed=false;}
                activity=lastLoop=screenChangedAt=nowMs();
                touchMode=model.screen==Screen::ArcadePicker?TouchMode::Picker:TouchMode::Tap;
            }
            continue;
        }

        // Credit only awake practice time within 30 seconds of the most recent input.
        if(settings.audioOk)model.addPracticeTime(std::min(now,activity+PracticeIdleMs)-lastLoop);
        lastLoop=now;
        bool sleep=false;
        bool pickerChanged=false;
        if(received) {
            activity=now;
            // Screen changes and lifts end a press, so a held card can't stay sunk.
            if(event.type==EventType::Back||event.type==EventType::Menu||
               event.type==EventType::Cycle||event.type==EventType::Sleep||
               event.type==EventType::Release)model.releaseTap(now);
            if(model.screen==Screen::ArcadePicker) {
                if(event.type==EventType::Sleep)sleep=true;
                else if(event.type==EventType::Back||event.type==EventType::Cycle) {
                    model.leaveArcade(now);
                    touchMode=TouchMode::Tap;
                    screenChangedAt=now;
                    picker={};
                } else if(!picker.released&&!picker.launch) {
                    if(event.type==EventType::Press&&!picker.pressed) {
                        ArcadeGame hit;
                        if(Arcade::pick(event.x,event.y,hit)) {
                            picker.pressed=hit;
                            pickerChanged=true;
                        }
                    } else if(picker.pressed&&(event.type==EventType::Tap||event.type==EventType::Release)) {
                        ArcadeGame hit;
                        picker.released=true;
                        picker.launch=event.type==EventType::Tap&&
                            Arcade::pick(event.x,event.y,hit)&&hit==*picker.pressed;
                        if(picker.launch)game=hit;
                    }
                }
            }
            else if(model.screen==Screen::Timing&&(event.type==EventType::Back||
                    event.type==EventType::Cycle||event.type==EventType::Menu))model.menu();
            else if(event.type==EventType::Back)model.choose();
            else if(event.type==EventType::Cycle)model.cycleScreen(now);
            else if(event.type==EventType::Menu) {
                if(model.screen==Screen::Menu)model.resume(now);else model.menu();
            } else if(event.type==EventType::Sleep)sleep=true;
            else if(event.type==EventType::Press)ui.press(model,settings,event.x,event.y,now);
            else if(event.type==EventType::Tap) {
                const auto beforeTap=model.screen;
                const auto action=ui.tap(model,settings,event.x,event.y,now);
                if(beforeTap==Screen::Menu&&model.screen==Screen::ArcadePicker) {
                    screenChangedAt=now;
                    touchMode=TouchMode::Picker;
                }
                if(action==UiAction::Volume) {
                    settings.volume=(settings.volume+1)%4;speech::volume(settings.volume);
                    model.setMuted(settings.volume==0,now);saveAt=now+1000;
                    model.previewSound(beepClip);
                } else if(action==UiAction::Brightness) {
                    settings.brightness=(settings.brightness+1)%4;
                    display_set_brightness(BrightnessLevels[settings.brightness]);
                    model.dirty=true;saveAt=now+1000;
                } else if(action==UiAction::TimingChanged)saveAt=now+1000;
                else if(action==UiAction::Sleep)sleep=true;
            }
        }
        // A held row stays down. A quick tap still shows the down frame for PickerPressMs.
        if(picker.released&&picker.pressedUntil&&now>=picker.pressedUntil) {
            picker.pressed.reset();
            picker.released=false;
            picker.pressedUntil=0;
            pickerChanged=true;
        }
        if(pickerChanged)model.dirty=true;
        if(!sleep&&picker.launchAt&&now>=picker.launchAt) {
            picker={};
            model.enterArcade();
        }
        const bool healthy=speech::healthy();
        if(healthy!=settings.audioOk){settings.audioOk=healthy;model.dirty=true;}
        if(healthy&&!sleep)model.tick(now,speech::busy());
        Plan plan;
        if(model.takePlan(plan))speech::submit(plan);
        if(model.screen==Screen::BreakIntro) {
            introOpacity=-1;
            screenChangedAt=activity=now;
            lastFrame=now-33;
            if(dimmed){display_dim(false);dimmed=false;}
            continue;
        }
        if(model.screen==Screen::Arcade) {
            startGame(now);
            continue;
        }
        const bool shouldDim=now-activity>DimAfterMs;
        if(shouldDim!=dimmed){display_dim(shouldDim);dimmed=shouldDim;}
        if(sleep||(now-activity>SleepAfterMs&&!speech::busy())) {
            picker={};
            if(saveAt){saveSettings(settings,model.timing);saveAt=0;}
            sleepDevice(model,display);activity=lastLoop=nowMs();dimmed=false;display_dim(false);
            nextBatteryRead=nextPowerRead=0;
        }
        const bool wifiConnected=assistant::settingsWifi(model.screen==Screen::Menu);
        if(settings.wifiConnected!=wifiConnected) {
            settings.wifiConnected=wifiConnected;
            model.dirty=true;
        }
        if(model.screen==Screen::Menu&&now>=nextPowerRead) {
            nextPowerRead=now+PowerRefreshMs;
            PowerState current=PowerState::Battery;
            if(pmu_usb_power())current=pmu_charging()?PowerState::Charging:PowerState::Usb;
            if(current!=power) {
                power=current;
                nextBatteryRead=0;
                model.dirty=true;
            }
        }
        if(model.screen==Screen::Menu&&now>=nextBatteryRead) {
            const int percent=pmu_battery_percent();
            nextBatteryRead=nowMs()+BatteryRefreshMs;
            if(percent!=batteryPercent) {
                batteryPercent=percent;
                model.dirty=true;
            }
        }
        if(model.screen==Screen::Menu&&power==PowerState::Charging&&batteryPercent>=0&&batteryPercent<100
           &&Ui::chargeStep(now)!=Ui::chargeStep(lastFrame))
            model.dirty=true;
        // Show the card sinking on the very next frame, not up to one frame late.
        const bool pressedNow=received&&event.type==EventType::Press;
        if(model.dirty&&(pickerChanged||pressedNow||now-lastFrame>=33)) {
            ui.draw(model,settings,now,batteryPercent,power,picker.pressed);
            model.dirty=!display.present(gfx);
            if(!model.dirty&&model.screen==Screen::ArcadePicker) {
                if(picker.pressed&&!picker.pressedUntil)picker.pressedUntil=nowMs()+PickerPressMs;
                if(!picker.pressed&&picker.launch&&!picker.launchAt)picker.launchAt=nowMs()+PickerReleaseMs;
            }
            lastFrame=now;
        }
    }
}
}
extern "C" void app_main(void) {
    const auto cause=esp_sleep_get_wakeup_cause();
    if(cause==ESP_SLEEP_WAKEUP_EXT0||cause==ESP_SLEEP_WAKEUP_EXT1) {
        rtc_gpio_deinit(PIN_KEY_BOOT);
        rtc_gpio_deinit(PIN_KEY_PWR);
    }
    // Do not erase unrelated/older NVS silently during a firmware migration.
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(board_init());
    ESP_ERROR_CHECK(display_init(Display::ClockHz));
    if(xTaskCreatePinnedToCore(appTask,"klanktuin",12288,nullptr,6,nullptr,1)!=pdPASS)
        ESP_LOGE("klanktuin","cannot start UI task");
}
