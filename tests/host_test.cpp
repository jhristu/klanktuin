#include "arcade.h"
#include "arcade_art.h"
#include "audio_decode.h"
#include "maze.h"
#include "model.h"
#include "seaside.h"
#include "ui.h"
#include "image_cache.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace kt { const uint8_t *assets=nullptr; }
using namespace kt;

void save(wc::Gfx &g,const std::string &path) {
    std::ofstream out(path,std::ios::binary);
    out<<"P6\n466 466\n255\n";
    for(int y=0;y<466;++y)for(int x=0;x<466;++x) {
        const uint16_t swapped=g.pixels()[y*466+x];
        const uint16_t p=uint16_t(swapped>>8|swapped<<8);
        unsigned char rgb[]={uint8_t(((p>>11)&31)*255/31),uint8_t(((p>>5)&63)*255/63),uint8_t((p&31)*255/31)};
        if((x-232.5)*(x-232.5)+(y-232.5)*(y-232.5)>233*233)rgb[0]=rgb[1]=rgb[2]=0;
        out.write(reinterpret_cast<char *>(rgb),3);
    }
}
int main(int argc,char **argv) {
    assert(argc==4);
    std::ifstream in(argv[1],std::ios::binary);
    std::vector<uint8_t> blob((std::istreambuf_iterator<char>(in)),{});
    assert(blob.size()==assetBytes);assets=blob.data();
    std::ifstream musicIn(argv[3],std::ios::binary);
    std::vector<uint8_t> musicBlob((std::istreambuf_iterator<char>(musicIn)),{});
    assert(!musicBlob.empty() && musicBlob.size()==musicBytes);
    Plan plan;
    const auto correctListen = [](const Model &model) {
        return int(std::find(model.choices, model.choices+ListenChoiceCount, model.target)-model.choices);
    };
    Model m(42);
    m.start(Mode::Listen,0);assert(m.takePlan(plan)&&plan.count==1);
    const int correct=correctListen(m);
    const int wrong=correct==0?1:0;
    m.answer(wrong,100);m.answer(wrong,200);
    assert(m.hint&&m.mistakes==2&&m.screen==Screen::Play);
    assert(m.takePlan(plan)&&plan.items[0].clip==m.choices[wrong]&&plan.items[2].clip==m.target);
    m.answer(correct,300);assert(m.screen==Screen::Win);
    m.tick(5000,false);assert(m.screen==Screen::Win); // plan not submitted yet
    assert(m.takePlan(plan));
    m.tick(10000,true);assert(m.screen==Screen::Win); // long audio cannot be cut off
    m.tick(10001,false);assert(m.screen==Screen::Play);
    m.setMuted(true,11000);const int mistakes=m.mistakes;
    m.answer(wrong,11001);assert(m.mistakes==mistakes);
    assert(m.takePlan(plan)&&plan.count==0);
    m.setMuted(false,12000);assert(m.takePlan(plan)&&plan.count==1);
    m.choose();assert(m.takePlan(plan)&&plan.count==0);

    // Review survives a restart, advances by answered rounds, and decays with clean recall.
    Model review(42);
    const auto emptyReview = review.reviewData(Mode::Listen);
    review.start(Mode::Listen,0);
    const int missedSound = review.target;
    const int rightChoice = correctListen(review);
    const int wrongChoice = rightChoice == 0 ? 1 : 0;
    review.answer(wrongChoice,100);
    assert(review.reviewDirty(Mode::Listen));
    const auto savedReview = review.reviewData(Mode::Listen);
    review.answer(wrongChoice,200);
    review.answer(rightChoice,300);
    assert(review.reviewData(Mode::Listen) == savedReview);

    Model restarted(10);
    restarted.restoreReview(Mode::Listen,savedReview);
    assert(!restarted.reviewDirty(Mode::Listen));
    restarted.start(Mode::Read,0);
    const auto emptyReadReview = restarted.reviewData(Mode::Read);
    for (int i=0;i<ReadChoiceCount;++i) {
        if (restarted.pictures[i]!=restarted.current().picture) {
            restarted.answer(i,100);
            break;
        }
    }
    assert(restarted.reviewData(Mode::Read)!=emptyReadReview);
    assert(!restarted.reviewDirty(Mode::Build));
    assert(restarted.reviewData(Mode::Listen)==savedReview);
    restarted.start(Mode::Listen,86400000);
    assert(restarted.target!=missedSound);
    assert(restarted.reviewData(Mode::Listen)==savedReview); // An unanswered round and time away do not count.

    const auto answerListen = [&](Model &model) {
        model.answer(correctListen(model),100);
        assert(model.screen==Screen::Win);
    };
    const auto ordinaryListen = [&](Model &model, int rounds) {
        for (int i=0;i<rounds;++i) {
            model.start(Mode::Listen,0);
            assert(model.target!=missedSound);
            answerListen(model);
        }
    };
    ordinaryListen(restarted,3);
    restarted.start(Mode::Listen,0);
    assert(restarted.target==missedSound);
    answerListen(restarted);

    Model later(23);
    later.restoreReview(Mode::Listen,restarted.reviewData(Mode::Listen));
    ordinaryListen(later,8);
    later.start(Mode::Listen,0);
    assert(later.target==missedSound);
    answerListen(later);
    for (int i=0;i<2;++i) {
        later.start(Mode::Listen,0);
        answerListen(later);
    }
    assert(later.reviewData(Mode::Listen)==emptyReview);

    // Two misses close together still get ordinary rounds between their reviews.
    Model crowded(42);
    int misses[2];
    for (int &sound : misses) {
        crowded.start(Mode::Listen,0);
        sound=crowded.target;
        crowded.answer(crowded.choices[0]==sound?1:0,100);
    }
    // The second missed round already counts toward the first item's wait.
    for (int i=0;i<2;++i) {
        crowded.start(Mode::Listen,0);
        assert(crowded.target!=misses[0]&&crowded.target!=misses[1]);
        answerListen(crowded);
    }
    crowded.start(Mode::Listen,0);
    const int firstReview = crowded.target;
    assert(firstReview==misses[0]||firstReview==misses[1]);
    answerListen(crowded);
    for (int i=0;i<2;++i) {
        crowded.start(Mode::Listen,0);
        assert(crowded.target!=misses[0]&&crowded.target!=misses[1]);
        answerListen(crowded);
    }
    crowded.start(Mode::Listen,0);
    assert(crowded.target==(firstReview==misses[0]?misses[1]:misses[0]));

    // Completing a Build review after an automatic tile hint keeps it in short review.
    Model builder(42);
    int wrongTile = -1;
    for (size_t attempt=0;attempt<wordCount&&wrongTile<0;++attempt) {
        builder.start(Mode::Build,0);
        for (int i=0;i<builder.current().length;++i) {
            if (builder.tray[i]!=builder.current().tiles[0]) {
                wrongTile=i;
                break;
            }
        }
    }
    assert(wrongTile>=0);
    const int missedWord = builder.word;
    builder.answer(wrongTile,100);
    const auto finishBuild = [](Model &model, int64_t now) {
        for (int position=0;position<model.current().length;++position) {
            int tile=0;
            while (tile<model.current().length &&
                   (model.used[tile]||model.tray[tile]!=model.current().tiles[position])) ++tile;
            assert(tile<model.current().length);
            model.answer(tile,now++);
            assert(model.filled==position+1);
        }
        assert(model.screen==Screen::Win);
    };
    for (int i=0;i<3;++i) {
        builder.start(Mode::Build,0);
        assert(builder.word!=missedWord);
        finishBuild(builder,100);
    }
    builder.start(Mode::Build,0);
    assert(builder.word==missedWord&&builder.takePlan(plan));
    builder.tick(4500,false);
    assert(builder.takePlan(plan)&&builder.lit==0);
    finishBuild(builder,4600);
    for (int i=0;i<3;++i) {
        builder.start(Mode::Build,0);
        assert(builder.word!=missedWord);
        finishBuild(builder,100);
    }
    builder.start(Mode::Build,0);
    assert(builder.word==missedWord);

    // Build every word, including repeated tiles and the single-tile ui/ei words.
    bool swappedSoundVariants = false;
    for(size_t w=0;w<wordCount;++w) {
        m.start(Mode::Build,0);m.word=w;m.filled=0;
        for(int i=0;i<m.current().length;++i){m.tray[i]=m.current().tiles[i];m.used[i]=false;}
        for (int i=1;i<m.current().length;++i) {
            if (m.tray[0]!=m.tray[i] && tileSpellings[m.tray[0]]==tileSpellings[m.tray[i]]) {
                std::swap(m.tray[0],m.tray[i]);
                swappedSoundVariants = true;
                break;
            }
        }
        m.takePlan(plan);
        for(int i=0;i<m.current().length;++i) {
            assert(m.matchesNextTile(i));
            m.answer(i,100+i*100);
            assert(m.filled==i+1&&m.used[i]);
            assert(m.takePlan(plan));
            assert(plan.items[0].clip==tileSounds[m.current().tiles[i]]);
        }
        assert(m.screen==Screen::Win);
        if(m.current().clip!=NoClip) assert(plan.items[plan.count-1].clip==m.current().clip);
        else assert(plan.items[plan.count-1].clip==
                    tileSounds[m.current().tiles[m.current().length-1]]);
        m.tick(100000,true);assert(m.screen==Screen::Win);
        m.tick(100001,false);assert(m.screen==Screen::Play);
    }
    assert(swappedSoundVariants);
    m.start(Mode::Build,0);m.takePlan(plan);
    m.tick(5000,true);assert(!m.takePlan(plan));
    m.tick(9499,false);assert(!m.takePlan(plan));
    m.tick(9501,false);assert(m.takePlan(plan));
    assert(plan.items[0].clip==tileSounds[m.current().tiles[0]]);
    m.menu();assert(m.takePlan(plan)&&plan.count==0);
    m.tick(100000,false);assert(!m.takePlan(plan));
    m.resume(100001);assert(m.screen==Screen::Play);

    // Every word now has a regenerated Dutch whole-word clip, including trommel.
    size_t trommel = 0;
    for (size_t i = 0; i < wordCount; ++i) {
        assert(words[i].clip != NoClip);
        if (std::string(words[i].text) == "trommel") trommel = i;
    }
    // Success ends with the whole-word recording, not a phoneme sequence.
    m.start(Mode::Read, 0); m.word = uint16_t(trommel); m.takePlan(plan);
    m.pictures[3] = m.current().picture;
    m.answer(3, 300);
    assert(m.screen == Screen::Win && m.takePlan(plan));
    assert(plan.items[plan.count - 1].clip == m.current().clip);

    // The upper button skips the game on startup and preserves a round once started.
    Model nav(42);
    nav.cycleScreen(0);assert(nav.screen==Screen::Menu);
    nav.cycleScreen(100);assert(nav.screen==Screen::Choose);
    nav.cycleScreen(200);assert(nav.screen==Screen::Menu);
    nav.cycleScreen(300);assert(nav.screen==Screen::Choose);
    nav.start(Mode::Build,400);
    nav.word=uint16_t(trommel);
    std::copy_n(nav.current().tiles,nav.current().length,nav.tray);
    nav.answer(0,500);assert(nav.filled==1&&nav.used[0]);
    nav.cycleScreen(600);assert(nav.screen==Screen::Menu);
    nav.cycleScreen(700);assert(nav.screen==Screen::Choose);
    nav.cycleScreen(800);assert(nav.screen==Screen::Play&&nav.mode==Mode::Build);
    assert(nav.word==trommel&&nav.filled==1&&nav.used[0]);

    // Breaks are earned across rounds and start only after success audio drains.
    constexpr int64_t defaultPracticeMs=300000,defaultBreakMs=120000;
    Model practice(42);
    practice.addPracticeTime(defaultPracticeMs); // chooser time does not count
    practice.start(Mode::Listen,0);
    auto winListen = [&](int64_t now) {
        practice.answer(correctListen(practice),now);
        assert(practice.screen==Screen::Win);
    };
    winListen(100);
    assert(practice.takePlan(plan));
    practice.tick(2000,false);
    assert(practice.screen==Screen::Play);
    practice.addPracticeTime(defaultPracticeMs-1);
    practice.menu();
    practice.addPracticeTime(defaultPracticeMs); // menu time does not count
    practice.resume(2100);
    winListen(2200);
    assert(practice.takePlan(plan));
    practice.tick(4000,false);
    assert(practice.screen==Screen::Play);
    practice.addPracticeTime(1);
    practice.tick(4100,false);
    assert(practice.screen==Screen::Play); // don't interrupt the current round
    winListen(4200);
    practice.tick(6000,false);
    assert(practice.screen==Screen::Win&&practice.takePlan(plan));
    practice.tick(6100,true);
    assert(practice.screen==Screen::Win);
    practice.tick(6200,false);
    assert(practice.screen==Screen::BreakIntro&&practice.inArcade());
    assert(practice.breakRemaining(9200)==0);
    auto skippedIntro=practice;
    skippedIntro.leaveArcade(6300);
    assert(skippedIntro.screen==Screen::Play&&skippedIntro.takePlan(plan));
    practice.beginBreak(9200);
    assert(practice.screen==Screen::Break);
    assert(practice.breakRemaining(9200)==defaultBreakMs);
    assert(practice.breakRemaining(9200+defaultBreakMs-1)==1);
    assert(practice.breakRemaining(9200+defaultBreakMs)==0);
    practice.addPracticeTime(defaultPracticeMs);
    practice.leaveArcade(9200+defaultBreakMs);
    assert(practice.screen==Screen::Play&&practice.mode==Mode::Listen);
    assert(practice.takePlan(plan)&&plan.items[0].clip==practice.target);
    winListen(130000);
    assert(practice.takePlan(plan));
    practice.tick(132000,false);
    assert(practice.screen==Screen::Play); // a new five-minute interval

    // Known G.711 values and resampling continuity/edges for every real clip.
    assert(mulaw(0xff)==0&&mulaw(0x7f)==0&&mulaw(0x80)==32124&&mulaw(0)==-32124);
    for(size_t c=0;c<clipCount;++c) {
        const auto &clip=clips[c];
        const auto &storage=clip.inMusicPartition?musicBlob:blob;
        assert(clip.offset+clip.bytes<=storage.size());
        const size_t count=outputSamples(clip);
        assert(count>0);
        // Compare against independently calculated linear interpolation across blocks.
        for(size_t j=0;j<count;j+=219) {
            const double position=double(j)*clip.rate/OutputRate;
            const size_t n=clip.bytes/(clip.encoding==Encoding::Pcm16?2:1);
            const size_t at=std::min<size_t>(size_t(position),n-1);
            const double frac=position-std::floor(position);
            const double expected=sourceSample(clip,storage.data(),at)*(1-frac)+
                                  sourceSample(clip,storage.data(),std::min(at+1,n-1))*frac;
            assert(std::abs(decodeSample(clip,storage.data(),j)-expected)<1.01);
        }
        (void)decodeSample(clip,storage.data(),count-1);
    }
    assert(initImageCache());
    for(size_t i=0;i<wordCount;++i)assert(imagePixels(pictures[i]));
    for(size_t i=0;i<tileCount;++i) {
        for(const auto &im:letters[i])assert(imagePixels(im));
        for(const auto &im:gameLetters[i])assert(imagePixels(im));
    }
    for(int i=0;i<CountLabels;++i)assert(imagePixels(labels[i]));
    for(int i=0;i<CountIcons;++i)assert(imagePixels(icons[i]));
    wc::Gfx gfx;assert(gfx.init());Ui ui(gfx);Settings settings;
    m.choose();ui.draw(m,settings,0);save(gfx,std::string(argv[2])+"/choose.ppm");
    const auto idleFace=gfx.pixels()[120*wc::Gfx::W+110];
    ui.press(m,settings,110,120,10);
    ui.draw(m,settings,10);
    assert(m.screen==Screen::Choose&&gfx.pixels()[120*wc::Gfx::W+110]!=idleFace);
    ui.tap(m,settings,233,233,30); // Lift in the inactive center.
    ui.draw(m,settings,30);
    assert(m.screen==Screen::Choose&&gfx.pixels()[120*wc::Gfx::W+110]==idleFace);
    for(const auto mode:{Mode::Listen,Mode::Read,Mode::Build}) {
        m.start(mode,0);ui.draw(m,settings,0);
        save(gfx,std::string(argv[2])+"/"+(mode==Mode::Listen?"listen":mode==Mode::Read?"read":"build")+".ppm");
    }
    // A card sinks under the finger, stays down while it is held, and springs back on the lift.
    {
        const auto *fontein=std::find_if(words,words+wordCount,[](const Word &word) {
            return std::string(word.text)=="fontein";
        });
        assert(fontein!=words+wordCount);
        Model pressed(7);
        pressed.start(Mode::Build,0);
        pressed.word=fontein-words;
        const auto &word=pressed.current();
        for(int i=0;i<word.length;++i){pressed.tray[i]=word.tiles[i];pressed.used[i]=false;}
        const int cx=tileX(0,word.length),top=trayY(word.length)-41,bottom=top+81;
        const auto pixel=[&](int px,int py) { return gfx.pixels()[py*wc::Gfx::W+px]; };
        ui.draw(pressed,settings,0);
        const auto above=pixel(cx,top+2);
        const auto below=pixel(cx,bottom-2);
        ui.press(pressed,settings,cx,trayY(word.length),0);
        ui.draw(pressed,settings,0);                          // the very frame the finger lands
        assert(pixel(cx,top+2)!=above);                       // the top edge has come down
        assert(pixel(cx,bottom-2)!=below);                    // and the bottom edge has come up
        save(gfx,std::string(argv[2])+"/build-pressed.ppm");
        const auto pressedTop=pixel(cx,top+2);
        ui.draw(pressed,settings,900);
        assert(pixel(cx,top+2)==pressedTop);                  // held: it does not drift
        pressed.releaseTap(900);                              // lift without a tap
        ui.draw(pressed,settings,900+TapAnimation::DurationMs);
        assert(pixel(cx,top+2)==above);
        assert(pixel(cx,bottom-2)==below);                    // back to its resting footprint
        assert(pressed.filled==0);
        ui.press(pressed,settings,cx,trayY(word.length),1000);
        ui.tap(pressed,settings,cx,trayY(word.length),1300);   // the lift places the letter
        assert(pressed.filled==1&&pressed.used[0]);
        ui.draw(pressed,settings,1310);
        assert(pixel(cx,top+2)!=above);                       // still pressed around the letter

        // After spelling "fon", the second n remains available, but f must not return.
        ui.tap(pressed,settings,tileX(1,word.length),trayY(word.length),1400);
        ui.tap(pressed,settings,tileX(2,word.length),trayY(word.length),1500);
        assert(pressed.filled==3&&pressed.used[2]&&!pressed.used[5]);
        assert(pressed.takePlan(plan));

        // Pressing a used tray slot must leave the empty tray and placed letter alone.
        const int64_t afterPlacement=1500+TapAnimation::DurationMs;
        pressed.tick(afterPlacement,false);
        ui.draw(pressed,settings,afterPlacement);
        const auto emptyTray=pixel(cx,top+2);
        const auto placedTile=pixel(cx,220);
        ui.press(pressed,settings,cx,trayY(word.length),afterPlacement+10);
        ui.draw(pressed,settings,afterPlacement+10);
        assert(pixel(cx,top+2)==emptyTray&&pixel(cx,220)==placedTile);
        assert(pressed.tapAnimation().control==TapControl::None);
        ui.tap(pressed,settings,cx,trayY(word.length),afterPlacement+20);
        assert(pressed.filled==3&&pressed.used[0]&&!pressed.takePlan(plan));
    }
    // Exercise the layouts through the same hit testing used on the watch.
    constexpr int listenX[] = {174,292,174,292}, listenY[] = {232,232,350,350};
    Model listening(42);
    unsigned listenPositions=0;
    for(size_t round=0;round<soundCount;++round) {
        listening.start(Mode::Listen,0);
        for(int i=0;i<ListenChoiceCount;++i) {
            assert(listening.choices[i]<soundCount);
            assert(std::find(listening.choices,listening.choices+i,listening.choices[i])==listening.choices+i);
        }
        const int right=correctListen(listening);
        assert(right<ListenChoiceCount);
        listenPositions|=1u<<right;
        ui.tap(listening,settings,listenX[right],listenY[right],100);
        assert(listening.screen==Screen::Win);
    }
    assert(listenPositions==(1u<<ListenChoiceCount)-1);
    m.start(Mode::Listen,0);m.takePlan(plan);
    ui.tap(m,settings,233,125,50);
    assert(m.takePlan(plan)&&plan.count==1&&plan.items[0].clip==m.target);
    const int listenRight=correctListen(m);
    const int listenWrong=listenRight==3?2:3;
    ui.tap(m,settings,listenX[listenWrong],listenY[listenWrong],100);
    ui.tap(m,settings,listenX[listenWrong],listenY[listenWrong],200);
    assert(m.hint&&m.mistakes==2);
    ui.draw(m,settings,225);save(gfx,std::string(argv[2])+"/listen-hint.ppm");
    ui.tap(m,settings,listenX[listenRight],listenY[listenRight],500);
    assert(m.screen==Screen::Win);
    ui.draw(m,settings,1000);save(gfx,std::string(argv[2])+"/listen-win.ppm");
    // Each LEES picture is distinct and can be selected through the watch UI.
    constexpr int readX[] = {174,292,174,292}, readY[] = {278,278,386,386};
    Model reading(42);
    unsigned readPositions=0;
    for(int round=0;round<32;++round) {
        reading.start(Mode::Read,0);
        int answer=-1;
        for(int i=0;i<ReadChoiceCount;++i) {
            for(int j=0;j<i;++j)assert(reading.pictures[i]!=reading.pictures[j]);
            if(reading.pictures[i]==reading.current().picture)answer=i;
        }
        assert(answer>=0);
        readPositions|=1u<<answer;
        for(int i=0;i<ReadChoiceCount;++i) {
            if(i==answer)continue;
            ui.tap(reading,settings,readX[i],readY[i],100);
            assert(reading.screen==Screen::Play&&reading.wrong==i);
        }
        assert(reading.mistakes==3&&reading.hint);
        ui.tap(reading,settings,readX[answer],readY[answer],200);
        assert(reading.screen==Screen::Win);
        if(round==0) {
            ui.draw(reading,settings,400);save(gfx,std::string(argv[2])+"/read-win.ppm");
        }
    }
    assert(readPositions==(1u<<ReadChoiceCount)-1);
    // The exact target native UI is exercised for every word, including six tiles.
    for(size_t w=0;w<wordCount;++w) {
        m.start(Mode::Read,0);m.word=w;ui.draw(m,settings,0);
        for(int i=0;i<m.current().length;++i) {
            ui.tap(m,settings,tileX(i,m.current().length),163,1);
            assert(m.takePlan(plan)&&plan.items[0].clip==tileSounds[m.current().tiles[i]]);
        }
        m.start(Mode::Build,0);m.word=w;
        for(int i=0;i<m.current().length;++i){m.tray[i]=m.current().tiles[i];m.used[i]=false;}
        ui.draw(m,settings,0);
        if(m.current().length==6)save(gfx,std::string(argv[2])+"/build-six.ppm");
        if(m.current().length==7)save(gfx,std::string(argv[2])+"/build-seven.ppm");
        int64_t tapAt=100;
        for(int i=0;i<m.current().length;++i) {
            ui.tap(m,settings,tileX(i,m.current().length),trayY(m.current().length),tapAt);
            assert(m.filled==i+1);
            if(m.current().length==6&&i==1) {
                const int x=tileX(i,m.current().length);
                const int top=trayY(m.current().length)-41;
                ui.draw(m,settings,tapAt+40);
                const auto pixel=[&](int y) { return gfx.pixels()[y*wc::Gfx::W+x]; };
                const auto pressedFace=pixel(top+10);
                assert(pixel(top+2)!=pressedFace); // card has moved down
                ui.draw(m,settings,tapAt+TapAnimation::DurationMs);
                assert(pixel(top+10)!=pressedFace); // tray is a placeholder again
                save(gfx,std::string(argv[2])+"/build-progress.ppm");
                // A placed tile is still replayable at its new position.
                ui.tap(m,settings,tileX(0,m.current().length),244,tapAt+180);
                assert(m.takePlan(plan)&&plan.items[0].clip==tileSounds[m.current().tiles[0]]);
            }
            tapAt+=250;
        }
        assert(m.screen==Screen::Win);
        if(m.current().length==6) {
            ui.draw(m,settings,tapAt);save(gfx,std::string(argv[2])+"/build-win.ppm");
        }
    }
    assert(beepClip<clipCount);
    m.menu();ui.draw(m,settings,0,72);save(gfx,std::string(argv[2])+"/menu.ppm");
    const std::vector<wc::Color> menuWithoutCharging(gfx.pixels(),gfx.pixels()+wc::Gfx::W*wc::Gfx::H);
    ui.draw(m,settings,0,72,PowerState::Charging);save(gfx,std::string(argv[2])+"/menu-charging.ppm");
    assert(!std::equal(menuWithoutCharging.begin(),menuWithoutCharging.end(),gfx.pixels()));
    const std::vector<wc::Color> chargingBase(gfx.pixels(),gfx.pixels()+menuWithoutCharging.size());
    const auto changedPixels=[&]() {
        int count=0;
        for(size_t i=0;i<chargingBase.size();++i)
            if(chargingBase[i]!=gfx.pixels()[i])++count;
        return count;
    };
    ui.draw(m,settings,500,72,PowerState::Charging);
    const int partial=changedPixels();
    ui.draw(m,settings,1000,72,PowerState::Charging);
    assert(partial>0&&changedPixels()>partial);
    save(gfx,std::string(argv[2])+"/menu-top-up.ppm");
    ui.draw(m,settings,2500,72,PowerState::Charging);
    assert(changedPixels()==0);
    ui.draw(m,settings,1000,72,PowerState::Usb);
    assert(changedPixels()==0); // USB without charging keeps the bolt but stops the fill.
    settings.wifiConnected=true;
    ui.draw(m,settings,0,72,PowerState::Charging);
    assert(changedPixels()>0);
    save(gfx,std::string(argv[2])+"/menu-wifi.ppm");
    settings.wifiConnected=false;
    ui.draw(m,settings,1000,72,PowerState::Battery);
    assert(std::equal(menuWithoutCharging.begin(),menuWithoutCharging.end(),gfx.pixels()));
    // Both timing rows use the watch's touch targets and independently drive the transition.
    constexpr int64_t presetMs[]={30000,120000,300000};
    for(int i=0;i<3;++i) {
        Model timed(42);
        timed.start(Mode::Listen,0);
        timed.menu();
        assert(ui.tap(timed,settings,337,92,0)==UiAction::None&&timed.screen==Screen::Timing);
        ui.tap(timed,settings,131+i*102,177,0);
        const int breakPreset=(i+1)%3;
        ui.tap(timed,settings,131+breakPreset*102,305,0);
        if(i==0) {
            ui.draw(timed,settings,0);
            save(gfx,std::string(argv[2])+"/timing.ppm");
        }
        assert(ui.tap(timed,settings,233,416,0)==UiAction::None&&timed.screen==Screen::Menu);
        assert(timed.beforeMenu==Screen::Play);
        timed.resume(0);
        timed.addPracticeTime(presetMs[i]-1);
        timed.answer(correctListen(timed),0);
        assert(timed.takePlan(plan));
        timed.tick(1300,false);
        assert(timed.screen==Screen::Play);
        timed.addPracticeTime(1);
        timed.answer(correctListen(timed),1400);
        assert(timed.takePlan(plan));
        timed.tick(2700,false);
        assert(timed.screen==Screen::BreakIntro);
        timed.beginBreak(5700);
        assert(timed.screen==Screen::Break&&timed.breakRemaining(5700)==presetMs[breakPreset]);
    }
    assert(ui.tap(m,settings,233,137,0)==UiAction::Volume);
    assert(ui.tap(m,settings,233,185,0)==UiAction::Brightness);
    assert(ui.tap(m,settings,233,281,0)==UiAction::Sleep);
    assert(ui.tap(m,settings,233,233,0)==UiAction::None&&m.screen==Screen::Play);
    m.menu();assert(ui.tap(m,settings,233,329,0)==UiAction::None&&m.screen==Screen::Play);
    // The last row stays tappable through the gap and the area above the footer.
    m.menu();assert(ui.tap(m,settings,233,305,0)==UiAction::None&&m.screen==Screen::Play);
    m.menu();assert(ui.tap(m,settings,233,360,0)==UiAction::None&&m.screen==Screen::Play);
    // From the chooser there is no paused round, so VERDER starts the last mode.
    m.choose();m.menu();assert(ui.tap(m,settings,233,329,0)==UiAction::None);
    assert(m.screen==Screen::Play&&m.takePlan(plan));
    m.previewSound(beepClip);
    assert(m.takePlan(plan)&&plan.count==1&&plan.items[0].clip==beepClip);
    m.setMuted(true,0);m.previewSound(beepClip);
    assert(m.takePlan(plan)&&plan.count==0);
    m.setMuted(false,0);

    // Three quick taps open the picker; leaving a game preserves the paused word.
    nav.menu();
    ui.tap(nav,settings,233,400,1000);
    ui.tap(nav,settings,233,400,1200);
    assert(nav.screen==Screen::Menu);
    ui.tap(nav,settings,233,400,2200); // too late, starts a new sequence
    ui.tap(nav,settings,233,400,2400);
    assert(ui.tap(nav,settings,233,185,2500)==UiAction::Brightness); // resets sequence
    ui.tap(nav,settings,233,400,2600);
    assert(nav.screen==Screen::Menu);
    ui.tap(nav,settings,233,400,2800);
    ui.tap(nav,settings,233,400,3000);
    assert(nav.screen==Screen::ArcadePicker&&!nav.inArcade());
    drawBreakIntro(gfx,0);
    assert(std::all_of(gfx.pixels(),gfx.pixels()+wc::Gfx::W*wc::Gfx::H,
                       [](wc::Color color){return color==wc::colors::black;}));
    drawBreakIntro(gfx,255);
    save(gfx,std::string(argv[2])+"/break-intro.ppm");
    ui.draw(nav,settings,3000);
    save(gfx,std::string(argv[2])+"/arcade-picker.ppm");
    ArcadeGame picked=ArcadeGame::Maze;
    constexpr ArcadeGame games[]={ArcadeGame::Maze,ArcadeGame::Echo,ArcadeGame::Hoops,
                                 ArcadeGame::Flappy,ArcadeGame::GrandPrix,ArcadeGame::Horse};
    for (uint32_t i=0;i<6;++i) {
        const int x=i%2?313:153, y=130+105*(i/2);
        assert(Arcade::pick(x,y-12,picked)&&picked==games[i]);
        assert(Arcade::pick(x,y+32,picked)&&picked==games[i]);
        assert(!Arcade::pick(233,y,picked));
        assert(!Arcade::pick(x,y+52,picked));
    }
    Arcade rotation;
    for(int cycle=0;cycle<2;++cycle) {
        for(auto game:games) {
            assert(rotation.nextBreakGame()==game);
            rotation.start(ArcadeGame::Echo,42);
        }
    }
    assert(usesTilt(ArcadeGame::GrandPrix)&&!usesTilt(ArcadeGame::Horse));
    nav.enterArcade();
    nav.tick(3000+defaultBreakMs,false);
    assert(nav.screen==Screen::Arcade&&nav.inArcade());
    nav.leaveArcade(3000+defaultBreakMs);
    assert(nav.screen==Screen::ArcadePicker);
    nav.leaveArcade(3000+defaultBreakMs);
    assert(nav.screen==Screen::Menu);
    ui.tap(nav,settings,233,329,124000);
    assert(nav.screen==Screen::Play&&nav.word==trommel&&nav.filled==1&&nav.used[0]);

    Arcade arcade;
    auto stepArcade=[&arcade](int frames) {
        for(int i=0;i<frames;++i)arcade.step(0.025f);
    };
    arcade.start(ArcadeGame::Echo,1);
    assert(!arcade.roundInProgress());
    assert(arcade.musicClip()==echoMusicClip);
    arcade.draw(gfx);
    save(gfx,std::string(argv[2])+"/echo-ready.ppm");
    const int rightPadPixel=233*wc::Gfx::W+390;
    const auto rightUnlit=gfx.pixels()[rightPadPixel];
    arcade.presented();
    arcade.pressEchoPad(390,233);
    arcade.releaseEchoPad(390,233,false); // Both events can arrive before the display draws.
    stepArcade(5);
    assert(arcade.dirty());
    arcade.draw(gfx);
    const auto rightPressed=gfx.pixels()[rightPadPixel];
    assert(rightPressed!=rightUnlit);
    save(gfx,std::string(argv[2])+"/echo-pressed.ppm");
    arcade.presented();
    stepArcade(2);
    assert(!arcade.dirty());
    stepArcade(2);
    assert(arcade.dirty());
    arcade.draw(gfx);
    assert(gfx.pixels()[rightPadPixel]==rightUnlit);

    arcade.pressEchoPad(390,233);
    arcade.draw(gfx);
    arcade.presented();
    stepArcade(16);
    assert(!arcade.dirty());
    arcade.draw(gfx);
    assert(gfx.pixels()[rightPadPixel]==rightPressed);
    arcade.releaseEchoPad(390,233,false);
    stepArcade(1);
    assert(arcade.dirty());
    arcade.draw(gfx);
    assert(gfx.pixels()[rightPadPixel]==rightUnlit);

    arcade.tap(233,233);
    assert(arcade.roundInProgress());
    assert(arcade.musicClip()==NoClip);
    stepArcade(20);
    arcade.draw(gfx);
    const auto *pixels=gfx.pixels();
    constexpr int HubRows=84;
    const auto *hubRows=pixels+192*wc::Gfx::W;
    const std::vector<wc::Color> hubBeforeNote(hubRows,hubRows+HubRows*wc::Gfx::W);
    stepArcade(4);
    assert(arcade.takeSound()==echoClips[1]);
    arcade.draw(gfx);
    assert(rightPressed==gfx.pixels()[rightPadPixel]);
    // Pressing a pad during the demonstration must leave the hub unchanged.
    for(int row=0;row<HubRows;++row) {
        const auto offset=row*wc::Gfx::W+156;
        assert(std::equal(hubBeforeNote.data()+offset,hubBeforeNote.data()+offset+154,hubRows+offset));
    }
    save(gfx,std::string(argv[2])+"/echo.ppm");
    stepArcade(24);
    arcade.draw(gfx);
    assert(gfx.pixels()[rightPadPixel]==rightUnlit);
    stepArcade(12);
    assert(arcade.musicClip()==NoClip);
    arcade.tap(340,126); // diagonal divider does not play a note
    assert(arcade.takeSound()==NoClip);
    arcade.draw(gfx);
    const auto leftUnlit=pixels[233*wc::Gfx::W+73];
    arcade.pressEchoPad(390,233);
    arcade.releaseEchoPad(390,233,true);
    assert(arcade.takeSound()==echoClips[1]); // correct answer, next round starts
    arcade.draw(gfx);
    assert(pixels[233*wc::Gfx::W+73]==leftUnlit); // no all-pad flash on success
    arcade.presented();
    assert(arcade.roundInProgress());
    stepArcade(33);
    assert(!arcade.roundInProgress()); // overtime ends before the next sequence
    stepArcade(27);
    assert(arcade.roundInProgress());
    assert(arcade.takeSound()==echoClips[1]); // the first note repeats
    stepArcade(70);
    const auto secondNote=arcade.takeSound();
    assert(secondNote==echoClips[1]);
    arcade.tap(233,73); // wrong pad, then retry
    assert(arcade.musicClip()==echoMusicClip&&arcade.takeSound()==arcadeMissClip);
    arcade.tap(233,233);
    stepArcade(24);
    assert(arcade.takeSound()!=NoClip);

    arcade.start(ArcadeGame::Echo,2);
    arcade.tap(233,233);
    stepArcade(24);
    assert(arcade.takeSound()==echoClips[2]);
    stepArcade(36);
    arcade.tap(233,420); // tap near the bottom of the lower wedge
    assert(arcade.takeSound()==echoClips[2]);

    arcade.start(ArcadeGame::Hoops,42);
    assert(arcade.musicClip()==hoopsMusicClip);
    assert(!arcade.roundInProgress());
    arcade.press(1000); // Correct power cannot rescue an off-center shot.
    assert(arcade.roundInProgress());
    arcade.release(1650);
    assert(arcade.takeSound()==hoopsShotClip);
    stepArcade(25);
    assert(arcade.takeSound()==arcadeMissClip&&arcade.roundInProgress());
    stepArcade(33);
    assert(!arcade.roundInProgress());
    arcade.start(ArcadeGame::Hoops,42);
    stepArcade(28); // The player has crossed into the center of the timing window.
    arcade.draw(gfx);
    save(gfx,std::string(argv[2])+"/hoops.ppm");
    const std::vector<wc::Color> fullCourt(gfx.pixels(),gfx.pixels()+wc::Gfx::W*wc::Gfx::H);
    arcade.presented();
    // Hoops restores the court from its 2x plate with an odd top clip.
    gfx.fillRect(92,43,282,396,wc::colors::magenta);
    arcade.draw(gfx);
    assert(std::equal(fullCourt.begin(),fullCourt.end(),gfx.pixels()));
    auto hoopsFrame=[&](int frames,const char *name) {
        for(int i=0;i<frames;++i) {
            stepArcade(1);
            arcade.draw(gfx);
            arcade.presented();
        }
        save(gfx,std::string(argv[2])+"/"+name+".ppm");
    };
    arcade.press(1000);
    stepArcade(26); // Holding freezes the player and doesn't shoot by itself.
    assert(arcade.takeSound()==NoClip);
    // The dotted guide above the player should only move a few pixels across a power threshold.
    for(int holdMs:{440,520,781}) {
        constexpr int GuidePixels=300*wc::Gfx::W;
        arcade.draw(gfx,1000+holdMs-1);
        const std::vector<wc::Color> before(gfx.pixels(),gfx.pixels()+GuidePixels);
        arcade.draw(gfx,1000+holdMs);
        int changed=0;
        for(int i=0;i<GuidePixels;++i)changed+=before[i]!=gfx.pixels()[i];
        assert(changed<72);
    }
    arcade.draw(gfx,1650);
    save(gfx,std::string(argv[2])+"/hoops-charge.ppm");
    arcade.presented();
    arcade.release(1650);
    hoopsFrame(12,"hoops-shot");
    hoopsFrame(13,"hoops-made");
    assert(arcade.takeSound()==arcadeSuccessClip);
    stepArcade(33);
    arcade.press(3000); // Off-center on the next attempt.
    arcade.release(3650);
    hoopsFrame(48,"hoops-missed");
    assert(arcade.takeSound()==arcadeMissClip);
    for(int holdMs:{0,439,440,519,520,780,781,2500}) {
        arcade.start(ArcadeGame::Hoops,42);
        stepArcade(28);
        arcade.press(1000);
        arcade.release(1000+holdMs);
        assert(arcade.takeSound()==hoopsShotClip);
        stepArcade(20);
        assert(arcade.takeSound()==NoClip); // The result cue waits for impact.
        stepArcade(5);
        auto expected=arcadeMissClip;
        if(holdMs==520||holdMs==780)expected=arcadeSuccessClip;
        if(holdMs>780)expected=hoopsBonkClip;
        assert(arcade.takeSound()==expected);
    }
    arcade.start(ArcadeGame::Hoops,42);
    int attempt=0;
    for(int holdMs:{0,439,440,439,0,439,439}) {
        stepArcade(28);
        arcade.press(1000);
        arcade.release(1000+holdMs);
        assert(arcade.takeSound()==hoopsShotClip);
        stepArcade(25);
        ++attempt;
        // The rim miss at 440 ms doesn't count toward the chant.
        const bool chant=attempt==4||attempt==7;
        assert(arcade.takeSound()==(chant?hoopsAirballClip:arcadeMissClip));
        stepArcade(40);
        assert(arcade.roundInProgress()==chant);
        if(chant)stepArcade(42);
        assert(!arcade.roundInProgress());
    }
    // Each start draws a shooter from the three-man squad.
    int shooters=0;
    for(uint32_t seed=1;seed<=12;++seed) {
        arcade.start(ArcadeGame::Hoops,seed);
        shooters|=1<<arcade.hoopsShooter();
    }
    assert(shooters==7); // All three players are reachable.
    for(uint32_t seed=1;seed<=6;++seed) {
        arcade.start(ArcadeGame::Hoops,seed);
        const auto first=arcade.hoopsShooter();
        stepArcade(28);
        arcade.press(1000);
        arcade.release(1650);
        stepArcade(58); // Flight and result finish; the next attempt steps up.
        assert(!arcade.roundInProgress());
        assert(arcade.hoopsShooter()!=first);
    }
    constexpr const char *ShirtNumbers[]={"7","10","23"};
    for(uint32_t seed:{1u,2u,3u}) {
        arcade.start(ArcadeGame::Hoops,seed);
        stepArcade(28);
        arcade.draw(gfx);
        save(gfx,std::string(argv[2])+"/hoops-player-"+
             ShirtNumbers[arcade.hoopsShooter()]+".ppm");
        arcade.presented();
    }

    // Slow panel refreshes must preserve the same takeoff and clearance times.
    for(int ms : {25,100}) {
        Arcade ride;
        ride.start(ArcadeGame::Horse,3);
        assert(ride.horseWeather()==HorseWeather::Rain);
        for(int elapsed=0;elapsed<1100;elapsed+=ms)ride.step(ms*.001f);
        ride.tap(233,233);
        ride.takeSound();
        for(int elapsed=0;elapsed<600;elapsed+=ms)ride.step(ms*.001f);
        assert(ride.horseClears()==1 && ride.horseStars()==1);
    }
    arcade.start(ArcadeGame::Horse,42);
    const int firstWeather=int(arcade.horseWeather());
    int coats=0;
    for(int i=0;i<3;++i) {
        coats|=1<<arcade.horseCoat();
        const int scene=(firstWeather+i)%3;
        assert(arcade.horseWeather()==HorseWeather(scene)&&arcade.roundInProgress());
        assert(arcade.musicClip()==horseMusicClip);
        stepArcade(26);
        arcade.draw(gfx);
        save(gfx,std::string(argv[2])+"/horse-weather-"+std::to_string(scene)+".ppm");
        stepArcade(65);
        assert(!arcade.roundInProgress());
        assert(arcade.musicClip()==NoClip);
        if(i<2)arcade.tap(233,170);
    }
    assert((coats&(coats-1))!=0); // Retries can draw a different horse.
    arcade.start(ArcadeGame::Horse,42);
    assert(int(arcade.horseWeather())==firstWeather);
    assert(arcade.roundInProgress()&&jumpsOnPress(ArcadeGame::Horse));
    // At 224 px/s the fore pair lands at 40 px, then the hind pair at 120 px.
    stepArcade(7);
    assert(arcade.takeSound()==NoClip);
    stepArcade(1);
    assert(arcade.takeSound()==hoofClip);
    stepArcade(13);
    assert(arcade.takeSound()==NoClip);
    stepArcade(5);
    assert(arcade.takeSound()==hoofClip);
    arcade.draw(gfx);
    save(gfx,std::string(argv[2])+"/horse.ppm");
    stepArcade(31);
    assert(arcade.takeSound()==arcadeMissClip);
    arcade.tap(150,160); // Ignore accidental retry during the collision.
    stepArcade(26);
    assert(!arcade.roundInProgress());
    arcade.tap(233,233);
    assert(arcade.roundInProgress());
    // Replay a retry for seed 42. Each delay starts at the last clear.
    constexpr int approaches[]={43,42,45,44,44,38,40,34,33,37};
    for(int fence=0;fence<10;++fence) {
        stepArcade(approaches[fence]-(fence==1?4:0)); // Clear the bale slightly early.
        assert(arcade.takeSound()==hoofClip);
        arcade.tap(100,300);
        assert(arcade.takeSound()==hoofClip);
        stepArcade(8);
        arcade.tap(200,100);
        assert(arcade.takeSound()==NoClip);
        if(!fence) {
            stepArcade(9);
            arcade.draw(gfx);
            save(gfx,std::string(argv[2])+"/horse-jump.ppm");
        }
        uint16_t cue=NoClip;
        for(int i=0;i<44&&cue==NoClip;++i) {
            stepArcade(1);
            cue=arcade.takeSound();
        }
        assert(cue==(fence==1?arcadeScoreClip:chimeClip));
        assert(arcade.horseStars()==(fence==0?1:fence));
        if(!fence) {
            arcade.draw(gfx);
            save(gfx,std::string(argv[2])+"/horse-perfect.ppm");
        }
    }
    stepArcade(26);
    assert(arcade.horseClears()==10&&arcade.roundInProgress()&&arcade.musicClip()!=NoClip);

    arcade.start(ArcadeGame::Horse,42);
    assert(arcade.roundInProgress());
    const auto weather=arcade.horseWeather();
    // Seed 42: play through the acceleration ramp and six full-speed jumps.
    constexpr int endless[]={43,55,40,43,42,43,36,38,33,32,36,30,
                             27,29,32,28,26,28,25,20,18,17,22,21,
                             18,21,17,15,17,16,14,16,14,17,15,17};
    int i=0;
    for(int delay:endless) {
        stepArcade(delay);
        if(i<4) {
            arcade.draw(gfx);
            save(gfx,std::string(argv[2])+"/horse-obstacle-"+std::to_string(i)+".ppm");
        }
        arcade.tap(233,233);
        assert(arcade.takeSound()==hoofClip);
        for(int j=0;j<36 && arcade.horseClears()==i;++j)stepArcade(1);
        assert(arcade.horseClears()==i+1 && arcade.horseStars()==i+1);
        assert(arcade.roundInProgress()&&arcade.takeSound()==chimeClip);
        ++i;
    }
    stepArcade(100);
    assert(!arcade.roundInProgress()&&arcade.takeSound()==arcadeMissClip);
    arcade.draw(gfx);
    save(gfx,std::string(argv[2])+"/horse-endless.ppm");
    arcade.tap(233,170);
    assert(arcade.roundInProgress()&&!arcade.horseClears()&&!arcade.horseStars());
    assert(int(arcade.horseWeather())==(int(weather)+1)%3);
    stepArcade(43);
    arcade.tap(233,233);
    stepArcade(26);
    assert(arcade.horseStars()==1); // Retry resets the pace as well as the score.

    arcade.start(ArcadeGame::Flappy,42);
    assert(arcade.musicClip()==NoClip&&!arcade.roundInProgress());
    arcade.draw(gfx);
    save(gfx,std::string(argv[2])+"/flappy.ppm");
    const int formerReturn=420*wc::Gfx::W+wc::Gfx::CX;
    const auto ground=gfx.pixels()[formerReturn];
    assert(ground==wc::rgb(152,126,97)); // The former footer is part of the scene.
    assert(arcade.flightTheme()==FlightTheme::Day);
    arcade.presented();
    arcade.tap(150,240);
    assert(arcade.musicClip()==flappyMusicClip&&arcade.takeSound()==birdFlapClip);
    constexpr int wingTipX=110;
    constexpr auto wingEdge=wc::rgb(195,103,43);
    arcade.draw(gfx);
    assert(gfx.pixels()[239*wc::Gfx::W+wingTipX]==wingEdge); // The flap starts with the wing extended below the tail.
    stepArcade(4);
    arcade.draw(gfx);
    assert(gfx.pixels()[199*wc::Gfx::W+wingTipX]==wingEdge); // The wing swings back above the tail.
    stepArcade(4);
    arcade.draw(gfx);
    assert(gfx.pixels()[190*wc::Gfx::W+wingTipX]!=wingEdge); // The wing settles into a glide.
    for(int flap=0;flap<2;++flap) {
        stepArcade(flap==0?19:27);
        arcade.tap(150,240);
        assert(arcade.takeSound()==birdFlapClip);
    }
    stepArcade(18); // The first pipe's trailing rim is still ahead of the bird's center.
    assert(arcade.takeSound()==NoClip);
    stepArcade(1); // The rim crosses the center while still overlapping the bird.
    assert(arcade.takeSound()==arcadeScoreClip);
    stepArcade(8);
    assert(arcade.takeSound()==NoClip); // Fully clearing the pipe doesn't score again.
    arcade.draw(gfx);
    assert(gfx.pixels()[formerReturn]==ground); // Flight preserves the static ground.

    // New games rotate the sky even when the course seed repeats.
    arcade.start(ArcadeGame::Flappy,42);
    assert(arcade.flightTheme()==FlightTheme::Sunset);
    arcade.draw(gfx);
    assert(gfx.pixels()[formerReturn]==wc::rgb(130,79,80));
    save(gfx,std::string(argv[2])+"/flappy-sunset.ppm");
    arcade.start(ArcadeGame::Flappy,42);
    assert(arcade.flightTheme()==FlightTheme::Night);
    arcade.draw(gfx);
    assert(gfx.pixels()[formerReturn]==wc::rgb(50,76,93));
    save(gfx,std::string(argv[2])+"/flappy-night.ppm");
    int skies=0;
    for(uint32_t seed=1;seed<=12;++seed) {
        arcade.start(ArcadeGame::Flappy,seed);
        skies|=1<<int(arcade.flightTheme());
    }
    assert(skies==7); // All three themes are reachable.

    // With seed 42, these flaps put the bird at the first pipe's upper rim.
    arcade.start(ArcadeGame::Flappy,42);
    arcade.tap(150,240);
    stepArcade(18);
    arcade.tap(150,240);
    stepArcade(18);
    arcade.tap(150,240);
    stepArcade(5);
    assert(arcade.takeSound()==birdFlapClip);
    stepArcade(1);
    assert(arcade.musicClip()==NoClip&&arcade.takeSound()==birdCrashClip);
    assert(arcade.roundInProgress());
    arcade.draw(gfx);
    assert(gfx.pixels()[formerReturn]!=ground); // The crash affects the whole scene.
    const std::vector<wc::Color> impact(gfx.pixels(),gfx.pixels()+wc::Gfx::W*wc::Gfx::H);
    arcade.presented();
    arcade.tap(150,240);
    assert(!arcade.dirty()); // The impact tap can't skip straight into a new flight.
    stepArcade(16);
    assert(arcade.takeSound()==NoClip&&!arcade.roundInProgress());
    arcade.draw(gfx);
    assert(!std::equal(impact.begin(),impact.end(),gfx.pixels()));
    save(gfx,std::string(argv[2])+"/flappy-crash.ppm");
    arcade.presented();
    stepArcade(10);
    assert(!arcade.dirty());
    arcade.tap(150,240);
    assert(arcade.flightTheme()==FlightTheme::Sunset); // A retry advances the sky.
    arcade.draw(gfx);
    assert(gfx.pixels()[formerReturn]==wc::rgb(130,79,80)); // Retrying paints the new scene.

    arcade.start(ArcadeGame::Flappy,42);
    arcade.tap(150,240);
    arcade.takeSound();
    bool collectedSeed=false;
    for(int frame=0;frame<160 && !collectedSeed;++frame) {
        if(frame>=24 && (frame-24)%28==0)arcade.tap(150,240);
        stepArcade(1);
        const auto sound=arcade.takeSound();
        assert(sound!=birdCrashClip);
        collectedSeed=sound==birdTurboClip;
    }
    assert(collectedSeed);
    const auto turboPips=[&] {
        arcade.draw(gfx);
        int lit=0;
        for(int i=0;i<5;++i)
            lit+=gfx.pixels()[131*wc::Gfx::W+wc::Gfx::CX-34+i*14]==wc::rgb(117,250,231);
        return lit;
    };
    int remainingPipes=turboPips();
    assert(remainingPipes==5);
    for(int frame=0;frame<80 && remainingPipes>0;++frame) {
        arcade.tap(150,240); // Taps do not interrupt autopilot or its launch cue.
        assert(arcade.takeSound()==NoClip);
        arcade.step(.05f);
        assert(arcade.musicClip()==flappyMusicClip);
        const int next=turboPips();
        assert(next==remainingPipes || next==remainingPipes-1);
        assert(arcade.takeSound()==(next==0?arcadeScoreClip:NoClip));
        remainingPipes=next;
    }
    assert(remainingPipes==0);
    // Two manual passes plus all five turbo passes make a 7 on the scoreboard.
    constexpr int digitLeft=wc::Gfx::CX-9;
    constexpr char seven[]="111001001001001";
    for(int i=0;i<15;++i) {
        const auto pixel=gfx.pixels()[(67+i/3*6)*wc::Gfx::W+digitLeft+i%3*6];
        assert((pixel==kt::seaside::cream)==(seven[i]=='1'));
    }
    arcade.tap(150,240);
    assert(arcade.takeSound()==birdFlapClip);

    arcade.start(ArcadeGame::GrandPrix,42);
    arcade.draw(gfx);
    save(gfx,std::string(argv[2])+"/grand-prix.ppm");
    arcade.presented();
    stepArcade(50);
    assert(!arcade.dirty()&&!arcade.keepAwake()&&!arcade.roundInProgress());
    arcade.tap(233,233);
    assert(arcade.keepAwake()&&arcade.musicClip()==raceMusicClip&&arcade.takeSound()==beepClip);
    stepArcade(41);
    assert(arcade.takeSound()==beepClip);
    stepArcade(40);
    assert(arcade.takeSound()==beepClip);
    stepArcade(40);
    assert(arcade.takeSound()==raceGoClip);
    Arcade bump=arcade;
    stepArcade(160);
    arcade.draw(gfx);
    save(gfx,std::string(argv[2])+"/grand-prix-racing.ppm");
    const auto speedReadout=[&] {
        std::vector<wc::Color> pixels;
        for (int y=65;y<90;++y) {
            const auto *center=gfx.pixels()+y*wc::Gfx::W+wc::Gfx::CX;
            pixels.insert(pixels.end(),center-52,center+52);
        }
        return pixels;
    };
    const auto fullSpeed=speedReadout();
    // With no steering input a skid cue can only come from oil. Exercise both
    // collecting a strip and missing it across mirrored tracks.
    bool sawTurbo=false, missedTurbo=false, sawOil=false;
    for (unsigned seed=1;seed<=12&&!(sawTurbo&&missedTurbo&&sawOil);++seed) {
        GrandPrix race;
        race.start(seed);
        race.tap();
        for (int i=0;i<121;++i) race.step(0.025f,0,1);
        int boosts=0;
        for (int frame=0;frame<520;++frame) {
            const auto cue=race.step(0.025f,0,1);
            if (cue==raceTurboClip) ++boosts;
            if (frame==212) {
                race.draw(gfx);
                const auto digits=speedReadout();
                if (std::find(digits.begin(),digits.end(),kt::seaside::sun)!=digits.end()) {
                    assert(boosts==1);
                    if (!sawTurbo) save(gfx,std::string(argv[2])+"/grand-prix-turbo.ppm");
                    sawTurbo=true;
                } else if (digits==fullSpeed) missedTurbo=true;
            }
            if (cue==raceSkidClip&&!sawOil) {
                for (int i=1;i<=42;++i) {
                    assert(race.step(0.025f,0,1)==NoClip);
                    race.draw(gfx);
                    if (i==8 || i==24 || i==32 || i==40)
                        save(gfx,std::string(argv[2])+"/grand-prix-spin-"+std::to_string(i)+".ppm");
                    if (i==16) {
                        assert(speedReadout()!=fullSpeed);
                        save(gfx,std::string(argv[2])+"/grand-prix-spin.ppm");
                    }
                }
                sawOil=true;
            }
        }
    }
    assert(sawTurbo&&missedTurbo&&sawOil);
    Arcade skid=bump;
    for (int frame=0;frame<70;++frame) skid.step(0.025f,0.0f,1.0f);
    Arcade weaving=skid;
    int screeches=0;
    for (int frame=0;frame<240;++frame) {
        skid.step(0.025f,1.0f,1.0f);
        if (skid.takeSound()==raceSkidClip) ++screeches;
    }
    assert(screeches==1); // Holding full lock past the cooldown must stay quiet.
    int weaveScreeches=0;
    for (int frame=0;frame<200;++frame) {
        weaving.step(0.025f,frame%40<20?1.0f:-1.0f,1.0f);
        if (weaving.takeSound()==raceSkidClip) ++weaveScreeches;
    }
    assert(weaveScreeches==1); // Repeated sharp turns share one cooldown.
    // Steer into the first rival's lane through the opening bends.
    bool bumped=false;
    for (int frame=0;frame<160&&!bumped;++frame) {
        bump.step(0.025f,frame>=105&&frame<130?-0.6f:0.0f,1.0f);
        bumped=bump.takeSound()==beepClip;
    }
    assert(bumped);
    bump.draw(gfx);
    assert(speedReadout()!=fullSpeed);
    for (int frame=0;frame<36;++frame) {
        bump.step(0.025f,0.0f,1.0f);
        assert(bump.takeSound()==NoClip);
    }
    bump.draw(gfx);
    assert(speedReadout()==fullSpeed);
    Arcade straight=arcade;
    for (int frame=0;frame<24;++frame) {
        arcade.step(0.025f,0.34f,1.0f);
        straight.step(0.025f,0.0f,1.0f);
    }
    straight.draw(gfx);
    const auto indicator=gfx.pixels()[440*wc::Gfx::W+wc::Gfx::CX];
    arcade.draw(gfx);
    assert(gfx.pixels()[440*wc::Gfx::W+wc::Gfx::CX]!=indicator);
    arcade.tap(233,233);
    arcade.draw(gfx);
    arcade.presented();
    stepArcade(120);
    assert(!arcade.dirty()&&!arcade.keepAwake()&&arcade.musicClip()==NoClip&&arcade.takeSound()==NoClip);
    assert(arcade.roundInProgress()); // Pausing doesn't end the current race.
    arcade.tap(233,233);
    assert(arcade.keepAwake());
    const uint16_t expectedLapCues[]={raceLapClip,raceFinalLapClip,raceFinishClip};
    size_t completedLaps=0;
    for (int frame=0;frame<55*40&&arcade.keepAwake();++frame) {
        arcade.step(0.025f,frame<80?0.34f:0.0f,1.0f);
        const auto cue=arcade.takeSound();
        if (cue!=NoClip&&cue!=beepClip&&cue!=raceSkidClip&&cue!=raceTurboClip) {
            assert(completedLaps<std::size(expectedLapCues));
            assert(cue==expectedLapCues[completedLaps++]);
            assert(arcade.keepAwake()==(cue!=raceFinishClip));
        }
        if (frame%40==0) arcade.draw(gfx);
    }
    assert(completedLaps==3&&!arcade.keepAwake()&&!arcade.roundInProgress());
    assert(arcade.musicClip()==NoClip);
    arcade.draw(gfx);
    save(gfx,std::string(argv[2])+"/grand-prix-finish.ppm");
    arcade.tap(233,233);
    assert(!arcade.keepAwake());
    arcade.tap(233,233);
    assert(arcade.keepAwake()&&arcade.takeSound()==beepClip);

    // At rest the pixels are stable; tilting down moves the marble on this board.
    arcade.start(ArcadeGame::Maze,42);
    assert(arcade.musicClip()==mazeMusicClip);
    assert(musicClipCount==6);
    for (auto id : {mazeMusicClip,echoMusicClip,hoopsMusicClip,flappyMusicClip,raceMusicClip,horseMusicClip}) {
        assert(id<musicClipCount && musicClips[id].rate==OutputRate/2);
        assert(outputSamples(musicClips[id])>10*OutputRate);
        assert(musicClips[id].offset+musicClips[id].bytes<=musicBlob.size());
        (void)decodeSample(musicClips[id],musicBlob.data(),outputSamples(musicClips[id])-1);
    }
    Maze maze;
    maze.start(42);
    maze.draw(gfx,300);
    const std::vector<wc::Color> firstMaze(gfx.pixels(),gfx.pixels()+wc::Gfx::W*wc::Gfx::H);
    maze.step(0,0,0.033f);
    assert(!maze.roundInProgress());
    maze.draw(gfx,300);
    assert(std::equal(firstMaze.begin(),firstMaze.end(),gfx.pixels()));
    save(gfx,std::string(argv[2])+"/maze.ppm");
    maze.draw(gfx,299);
    assert(!std::equal(firstMaze.begin(),firstMaze.end(),gfx.pixels()));
    const std::vector<wc::Color> refreshedTimer(gfx.pixels(),gfx.pixels()+wc::Gfx::W*wc::Gfx::H);
    maze.start(42);
    maze.draw(gfx,299);
    assert(std::equal(refreshedTimer.begin(),refreshedTimer.end(),gfx.pixels()));
    for (int frame=0;frame<12;++frame) maze.step(0,0.5f,0.033f);
    assert(maze.roundInProgress());
    maze.draw(gfx,300);
    assert(!std::equal(firstMaze.begin(),firstMaze.end(),gfx.pixels()));
    assert(std::equal(firstMaze.begin(),firstMaze.begin()+60*wc::Gfx::W,gfx.pixels()));
    maze.start(42);
    assert(!maze.roundInProgress());
    maze.draw(gfx);
    save(gfx,std::string(argv[2])+"/maze-arcade.ppm");
    for (uint32_t seed=1;seed<=64;++seed) {
        maze.start(seed);
        for (int frame=0;frame<180;++frame) {
            const float direction = frame * 0.06f;
            maze.step(std::cos(direction),std::sin(direction),0.033f);
            maze.draw(gfx,60-frame/30);
        }
    }
    std::free(gfx.pixels());
    std::printf("PASS: all %zu words, audio decoding, native UI, break timing and six arcade games.\n",
                wordCount);
}
