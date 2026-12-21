#include "arcade.h"
#include "arcade_art.h"
#include "pixel_ui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace kt {
namespace {
using wc::Gfx;
using wc::rgb;
constexpr int HorseX=128, Ground=340;
constexpr float JumpTime=.84f, LandingTime=.16f;
constexpr int Lunge=14;
// Matches the planted hoof travel in tools/springen.py.
constexpr int FrameTravel=10, Stride=12*FrameTravel, ForeBeat=4*FrameTravel;
constexpr auto White=rgb(255,249,221), Gold=rgb(255,195,96), Shadow=rgb(184,112,64);
constexpr int Clearance[]={36,32,30,12}; // Rail, hay bale, logs, water.

int speed(int cleared) {
    return 224+8*std::min(cleared,12)+20*std::clamp(cleared-12,0,18);
}

// Above 300 px/s, cap a leap at 252 px so the horse can land before
// the next takeoff even at the shortest obstacle spacing (378 px).
float jumpRate(int cleared) {
    return std::max(1.f,speed(cleared)/300.f);
}

int lift(float remaining) {
    const float t=remaining/JumpTime;
    return int(4*84*t*(1-t));
}

// All poses and obstacles share a ground anchor, even after transparent
// margins are trimmed by the content packer.
void sprite(Gfx &g,const ArcadeArt &art,int x,int bottom) {
    drawArcadeArt(g,art,(x&~1)-HorseX,(bottom&~1)-Ground);
}

void rainfall(Gfx &g,float seconds) {
    // The panel transfers one span per 16 rows. Space sky drops vertically
    // so distant drops rarely force a full-width transfer of a static band.
    constexpr int Horizon=242, SkyDrops=10;
    const int drift=int(seconds*Gfx::W/4);
    const int fall=int(seconds*Horizon/2);
    for(int i=0;i<SkyDrops;++i) {
        const int x=(i*137+Gfx::W-drift)%Gfx::W;
        const int y=(i*Horizon/SkyDrops+fall)%Horizon;
        g.line(x,y,x-3,y+10,rgb(198,222,238));
    }
    // Keep the denser spray in the bands that already scroll every frame.
    constexpr int Rows=Gfx::H-Horizon;
    const int slow=int(seconds*Rows*6/4), fast=int(seconds*Rows*10/4);
    for(int i=0;i<44;++i) {
        const bool near=i%3==0;
        const int x=(i*173+37*i*i+Gfx::W-drift)%Gfx::W;
        const int y=Horizon+(i*83+11*i*i+(near?fast:slow))%Rows;
        g.line(x,y,x-(near?4:2),y+(near?15:8),near?rgb(216,238,245):rgb(158,194,214));
    }
}

void pasture(Gfx &g,int distance,HorseWeather weather,float seconds) {
    const auto &field=horseFieldArt[int(weather)];
    // The hills stay on the horizon. Wrap the paddock rails and track independently.
    g.setClip(0,0,Gfx::W,242);
    drawArcadeArt(g,field);
    auto band=[&](int top,int bottom,int offset) {
        g.setClip(0,top,Gfx::W,bottom-top);
        const int x=(offset%Gfx::W)&~1;
        drawArcadeArt(g,field,-x);
        if(x)drawArcadeArt(g,field,Gfx::W-x);
    };
    band(242,300,distance/2);
    band(300,Gfx::H,distance);
    g.clearClip();
    if(weather==HorseWeather::Rain)rainfall(g,seconds);
}

void obstacle(Gfx &g,int x,int type,wc::Color shadow) {
    const auto &im=horseObstacles[type];
    if(x>=Gfx::W+im.w || x<=-im.w)return;
    pixelui::chamfer(g,(x&~1)-im.w,Ground-2,2*im.w,8,4,shadow);
    sprite(g,im,x,Ground);
}

void spray(Gfx &g,int x,float progress,bool wet) {
    for(int i=0;i<6;++i) {
        const int dx=int((28+i*9)*progress);
        const int dy=int((10+i%3*9)*4*progress*(1-progress));
        const int size=int(((wet?3:6)+i%3)*(1-progress));
        const auto color=wet?(i%2?rgb(222,248,255):rgb(121,195,222)):
                             (i%2?rgb(255,221,147):rgb(223,147,74));
        if(size)g.fillCircle(x-dx,Ground-dy+i%2*4,size,color);
    }
}
}

void Arcade::prepareRide() {
    horse_={};
    horse_.coat=random(3);
    horse_.weather=*nextHorseWeather_;
    nextHorseWeather_=HorseWeather((int(horse_.weather)+1)%3);
}

void Arcade::horseTap() {
    auto &h=horse_;
    if(h.stopped) {
        if(roundInProgress())return;
        prepareRide();
    } else {
        if(h.jump>0)return;
        // Judge the actual tap, independent of how frames straddle the rail.
        h.perfect=std::abs((h.fence-HorseX)/speed(h.score)*jumpRate(h.score)-JumpTime/2)<=.065f;
        h.jump=JumpTime;
        sound_=hoofClip;
    }
    dirty_=true;
}

void Arcade::horseStep(float dt) {
    auto &h=horse_;
    if(h.stopped) {
        if(roundInProgress()) {
            h.resultTime+=dt;
            dirty_=true;
        }
        return;
    }
    dirty_=true;
    const float travel=speed(h.score)*dt;
    if(h.weather==HorseWeather::Rain) {
        h.rainTime+=dt;
        if(h.rainTime>=4)h.rainTime-=4;
    }
    h.distance+=travel;
    if(h.distance>=2*Gfx::W)h.distance-=2*Gfx::W;
    h.celebration=std::max(0.f,h.celebration-dt);
    h.previous-=travel;
    h.fence-=travel;
    const float settling=std::min(h.landing,dt);
    h.landing-=settling;
    if(h.jump>0) {
        h.jump=std::max(0.f,h.jump-dt*jumpRate(h.score));
        if(!h.jump) {
            h.landing=LandingTime;
            h.stride=ForeBeat; // Touch down on the forelegs, even after an early tap.
            if(sound_==NoClip)sound_=hoofClip;
        }
    } else {
        const float before=h.stride;
        // The camera catches up after landing; planted hooves must still track the dirt.
        h.stride+=travel-Lunge*settling/LandingTime;
        // Two pairs of footfalls, then a quiet suspension phase.
        if((before<ForeBeat && h.stride>=ForeBeat) || h.stride>=Stride) {
            if(sound_==NoClip)sound_=hoofClip;
        }
        if(h.stride>=Stride)h.stride-=Stride;
    }
    // Only the hooves need to clear the rail. Give the edges a little leeway.
    if(h.fence<HorseX-40) {
        h.previous=h.fence;
        ++h.score;
        if(h.perfect) {
            ++h.stars;
            h.celebration=.56f;
        }
        sound_=h.perfect?chimeClip:arcadeScoreClip;
        h.fence=Gfx::W+random(96);
    } else if(h.fence<=HorseX+40 && lift(h.jump)<Clearance[h.score%4]) {
        h.stopped=true;
        sound_=arcadeMissClip;
    }
}

void Arcade::drawHorse(Gfx &g) const {
    const auto &h=horse_;
    const int scroll=int(h.distance), height=lift(h.jump);
    pasture(g,scroll,h.weather,h.rainTime);
    const bool wet=h.weather==HorseWeather::Rain;
    const auto shadow=wet?rgb(65,92,112):h.weather==HorseWeather::Sunset?rgb(102,63,87):Shadow;
    // Drive forward on takeoff, then settle back into stride following contact.
    const float air=h.jump/JumpTime;
    const int x=HorseX+int(Lunge*(h.jump?std::min(1.f,(1-air)*4):h.landing/LandingTime));
    const int radius=50-height/6;
    for(int y=-5;y<=5;++y) {
        const int half=radius-radius*y*y/40;
        g.hline(x-half,Ground+2+y,2*half,shadow);
    }
    if(!h.stopped) {
        if(air>.7f)spray(g,HorseX-32,(1-air)/.3f,wet);
        if(!h.jump && h.stride<60)spray(g,x-12,h.stride/60,wet);
        if(!h.jump && h.stride>=ForeBeat && h.stride<ForeBeat+60)
            spray(g,x+34,(h.stride-ForeBeat)/60,wet);
    }
    const int pose=air>.72f?12:air>.28f?13:air>0?14:int(h.stride)/FrameTravel;
    sprite(g,horseArt[h.coat*15+pose],x,Ground-height);
    if(h.score)obstacle(g,int(h.previous),(h.score-1)%4,shadow);
    obstacle(g,int(h.fence),h.score%4,shadow);
    const bool wide=h.stars>=1000;
    pixelui::hud(g,wide?110:128,32,wide?246:210,54,Gold);
    char score[16];
    g.textCentered(198,46,"PUNTEN",Gold,2,false);
    std::snprintf(score,sizeof score,"%d",h.score+h.stars);
    g.textCentered(198,68,score,White,h.score+h.stars<1000000?3:2,false);
    drawArcadeArt(g,horseStar,262,46);
    std::snprintf(score,sizeof score,"%d",h.stars);
    g.textCentered(wide?322:312,60,score,White,h.stars<10?4:h.stars<100?3:2,false);
    if(h.stopped) {
        pixelui::hud(g,110,118,246,82,Gold);
        g.textCentered(Gfx::CX,145,"OEPS!",White,4,false);
        if(!roundInProgress())
            g.textCentered(Gfx::CX,179,"TIK OPNIEUW",White,2,false);
    } else if(h.celebration>0) {
        const int y=106+int(30*h.celebration);
        pixelui::hud(g,144,y-20,176,40,Gold);
        drawArcadeArt(g,horseStar,156,y-14);
        g.textCentered(249,y,"PERFECT!",White,2,false);
    } else if(!h.score && !h.jump) {
        pixelui::hud(g,106,364,252,32,Gold);
        g.textCentered(Gfx::CX,380,"TIK OM TE SPRINGEN",White,2,false);
    }
}
}
