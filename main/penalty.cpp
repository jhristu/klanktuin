// Adapted from Tilt-a-tron's Penalty (games/penalty/penalty.c, LICENSE.upstream).
#include "penalty.h"
#include "content.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace kt {
namespace {
using wc::Gfx;
using wc::rgb;
constexpr int CX=Gfx::CX;
constexpr int GoalLeft=88, GoalRight=378, Crossbar=96, GoalLine=260, Post=8;
constexpr int KeeperY=172, Reach=60, KeeperMin=GoalLeft+Post+Reach, KeeperMax=GoalRight-Post-Reach;
constexpr int BallY=350, BallRadius=15;
constexpr int MeterWidth=172, MeterLeft=CX-MeterWidth/2, MeterY=395;
constexpr float MinPower=0.4f, PowerPeriod=2.0f, Pi=3.14159265f;
constexpr auto Ink=rgb(15,42,38), White=rgb(250,248,225), Sky=rgb(127,200,222);
constexpr auto Grass=rgb(35,119,76), Stripe=rgb(40,132,82), Net=rgb(39,77,82);
constexpr auto Open=rgb(144,247,166), Blocked=rgb(255,132,109), Gold=rgb(255,203,104);

float mix(float a,float b,float t) { return a+(b-a)*t; }

void pitch(Gfx &g) {
    g.fillRect(0,0,Gfx::W,GoalLine,Sky);
    g.fillCircle(64,85,21,rgb(198,232,233));
    g.fillCircle(87,91,15,rgb(198,232,233));
    g.fillCircle(390,65,21,rgb(198,232,233));
    g.fillCircle(369,72,14,rgb(198,232,233));
    for(int y=GoalLine;y<Gfx::H;y+=28)
        g.fillRect(0,y,Gfx::W,28,((y-GoalLine)/28)%2?Stripe:Grass);
    g.fillRect(0,GoalLine-1,Gfx::W,3,White);
    g.line(72,GoalLine,27,403,White);
    g.line(394,GoalLine,439,403,White);
    g.fillCircle(CX,BallY+9,5,White);

    g.fillRect(GoalLeft,Crossbar,GoalRight-GoalLeft,GoalLine-Crossbar,Net);
    constexpr auto Mesh=rgb(66,111,113);
    for(int x=GoalLeft+Post+9;x<GoalRight-Post;x+=16)
        g.vline(x,Crossbar+Post,GoalLine-Crossbar-Post,Mesh);
    for(int y=Crossbar+Post+9;y<GoalLine;y+=16)
        g.hline(GoalLeft+Post,y,GoalRight-GoalLeft-2*Post,Mesh);
    g.fillRect(GoalLeft,Crossbar,GoalRight-GoalLeft,Post,White);
    for(int x:{GoalLeft,GoalRight-Post}) {
        g.fillRect(x,Crossbar,Post,GoalLine-Crossbar,White);
        g.fillRect(x+Post-2,Crossbar+Post,2,GoalLine-Crossbar-Post,rgb(159,190,192));
    }
}

void keeper(Gfx &g,int x,int y,int stride,int stretch) {
    constexpr auto Shirt=rgb(248,168,53), Sleeve=rgb(188,93,35), Skin=rgb(224,160,119);
    for(int side:{-1,1}) {
        const int foot=x+side*(13+stride);
        g.line(x+side*9,y+20,foot,y+45,Ink);
        g.fillRect(foot-4,y+29,9,20,Ink);
        g.fillRect(foot-4,y+41,9,6,White);
        g.fillRect(foot-6,y+48,13,5,Ink);
        g.fillRect(x+side*26-14,y-3,28,12,Sleeve);
        const int glove=x+(side==1?std::max(40,stretch):std::min(-40,stretch));
        g.fillRect(std::min(x+side*30,glove),y,std::abs(glove-x-side*30)+1,7,Sleeve);
        g.fillCircle(glove,y+3,7,White);
    }
    g.fillRect(x-19,y-7,38,33,Shirt);
    g.fillRect(x-19,y+20,38,6,Sleeve);
    g.textCentered(x,y+7,"1",Ink,2,true);
    g.fillCircle(x,y-20,13,Skin);
    g.fillRect(x-11,y-32,22,8,Ink);
    g.fillRect(x-6,y-22,3,3,Ink);
    g.fillRect(x+3,y-22,3,3,Ink);
}
}

void Penalty::start() {
    *this=Penalty{};
    aimX_=CX;
    aimY_=192;
    keeperX_=CX+36;
}

void Penalty::aim(float dt,float xTilt,float yTilt,float zTilt) {
    const float pitch=std::atan2(zTilt,yTilt);
    if(!calibrated_) {
        // Take the player's natural grip as neutral, but wait if the watch is lying flat.
        if(yTilt>0.25f&&std::abs(pitch)<1.2f) {
            calibrated_=true;
            levelX_=xTilt;
            levelPitch_=pitch;
        }
        return;
    }

    const float k=1-std::exp(-dt/0.12f);
    tiltX_+=(xTilt-levelX_-tiltX_)*k;
    tiltPitch_+=(std::remainder(pitch-levelPitch_,2*Pi)-tiltPitch_)*k;
    const float sideways=std::abs(tiltX_)<0.035f?0:std::clamp(tiltX_,-1.0f,1.0f);
    const float tip=std::abs(tiltPitch_)<0.036f?0:std::clamp(tiltPitch_/0.9f,-1.0f,1.0f);
    aimX_=std::clamp(aimX_+sideways*160*dt,float(GoalLeft+Post+19),float(GoalRight-Post-19));
    aimY_=std::clamp(aimY_-tip*160*dt,float(Crossbar+Post+20),float(GoalLine-22));
}

bool Penalty::covered() const {
    // The keeper can reach the full height of the goal, so the gap is sideways.
    return std::abs(aimX_-keeperX_)<=Reach;
}

float Penalty::power() const {
    return 1-std::abs(2*powerCycle_/PowerPeriod-1);
}

uint16_t Penalty::tap() {
    if(phase_==Phase::Result&&time_>=0.55f) {
        phase_=Phase::Aim;
        powerCycle_=0;
    } else if(phase_==Phase::Aim) {
        const float strength=power();
        outcome_=strength<MinPower?Outcome::Short:covered()?Outcome::Saved:Outcome::Goal;
        flightTime_=mix(0.65f,0.28f,strength);
        const float distance=outcome_==Outcome::Short?mix(0.22f,0.65f,strength/MinPower):1;
        targetX_=mix(CX,aimX_,distance);
        targetY_=mix(BallY,aimY_,distance);
        diveX_=keeperX_;
        diveY_=KeeperY;
        if(outcome_==Outcome::Saved) {
            diveX_=std::clamp(aimX_,float(KeeperMin),float(KeeperMax));
            // Jump to the ball's height as well as across.
            diveY_+=std::clamp(aimY_-(KeeperY+8),-50.0f,50.0f);
        } else if(outcome_==Outcome::Goal&&std::abs(aimX_-keeperX_)>Reach) {
            const float edge=aimX_+std::copysign(Reach+12.0f,keeperX_-aimX_);
            diveX_=std::clamp(edge,float(KeeperMin),float(KeeperMax));
        }
        phase_=Phase::Kick;
        time_=0;
        return hoopsShotClip;
    }
    return NoClip;
}

uint16_t Penalty::step(float dt,float xTilt,float yTilt,float zTilt) {
    if(phase_==Phase::Aim) {
        aim(dt,xTilt,yTilt,zTilt);
        powerCycle_+=dt;
        if(powerCycle_>=PowerPeriod)powerCycle_-=PowerPeriod;
        keeperX_+=keeperDir_*(60+2*std::min(18u,goals_))*dt;
        if(keeperX_>=KeeperMax||keeperX_<=KeeperMin) {
            keeperX_=std::clamp(keeperX_,float(KeeperMin),float(KeeperMax));
            keeperDir_=-keeperDir_;
        }
    } else {
        time_+=dt;
        if(phase_==Phase::Kick&&time_>=flightTime_) {
            phase_=Phase::Result;
            time_=0;
            keeperX_=diveX_;
             if(outcome_!=Outcome::Goal)return arcadeMissClip;
             ++goals_;
             return penaltyGoalClip;
        }
        if(phase_==Phase::Result&&time_>=1.35f)tap();
    }
    return NoClip;
}

void Penalty::drawBall(Gfx &g,int x,int y,int radius) {
    g.fillCircle(x,y,radius,White);
    g.fillCircle(x,y,radius/3,Ink);
    for(int i=0;i<5;++i) {
        const float a=i*2*Pi/5-Pi/2;
        g.fillCircle(x+int(std::cos(a)*radius*0.68f),y+int(std::sin(a)*radius*0.68f),radius/5,Ink);
    }
}

void Penalty::draw(Gfx &g,bool firstFrame) const {
    if(!firstFrame)g.setClip(68,53,330,379);
    pitch(g);
    g.textCentered(CX,30,"PENALTY",Ink,2,true);
    char score[24];
    std::snprintf(score,sizeof(score),"GOALS %u",goals_);
    g.textCentered(CX,66,score,Ink,3,true);

    const bool aiming=phase_==Phase::Aim, result=phase_==Phase::Result;
    const float u=aiming?0:result?1:std::min(time_/flightTime_,1.0f);
    const float progress=u*u*(3-2*u);
    if(aiming) {
        for(int i=1;i<=12;++i) {
            const float t=i/13.0f;
            g.fillCircle(int(mix(CX,aimX_,t)),int(mix(BallY,aimY_,t)),2,rgb(123,181,151));
        }
    }
    const float keeperX=aiming?keeperX_:mix(keeperX_,diveX_,progress);
    const int stretch=!aiming&&outcome_==Outcome::Saved
        ?int((targetX_-keeperX)*progress):0;
    keeper(g,int(keeperX),int(mix(KeeperY,diveY_,progress)),
           aiming?int(4*std::sin(keeperX_*0.2f)):4,stretch);

    if(aiming) {
        const auto color=covered()?Blocked:Open;
        const int x=int(aimX_), y=int(aimY_);
        for(int r=14;r<=16;++r)g.circle(x,y,r,color);
        g.fillRect(x-22,y-1,9,3,color);
        g.fillRect(x+14,y-1,9,3,color);
        g.fillRect(x-1,y-22,3,9,color);
        g.fillRect(x-1,y+14,3,9,color);
        drawBall(g,CX,BallY,BallRadius);
    } else {
        const float arc=outcome_==Outcome::Short?6.0f:24.0f;
        const int x=int(mix(CX,targetX_,progress));
        const int y=int(mix(BallY,targetY_,progress)-std::sin(Pi*u)*arc);
        if(result&&outcome_==Outcome::Goal&&time_<0.4f) {
            const int radius=18+int(time_*54);
            for(int i=0;i<8;++i) {
                const float angle=i*Pi/4;
                g.fillCircle(x+int(radius*std::cos(angle)),y+int(radius*std::sin(angle)),2,Gold);
            }
        }
        drawBall(g,x,y,int(mix(BallRadius,9,progress)));
    }

    if(result) {
        const char *label=outcome_==Outcome::Goal?"GOAL!":
                          outcome_==Outcome::Saved?"GEHOUDEN!":"TE ZACHT";
        g.fillRect(CX-112,297,224,40,Ink);
        g.textCentered(CX,317,label,outcome_==Outcome::Goal?Open:Gold,3,true);
    }

    g.fillRect(MeterLeft-4,MeterY-4,MeterWidth+8,19,Ink);
    constexpr int Threshold=int(MeterWidth*MinPower);
    g.fillRect(MeterLeft,MeterY,MeterWidth,11,Net);
    const float strength=power();
    const int fill=int(MeterWidth*strength);
    g.fillRect(MeterLeft,MeterY,fill,11,strength>=MinPower?Open:Gold);
    g.fillRect(MeterLeft+Threshold,MeterY-2,2,15,White);
    g.textCentered(CX,378,aiming?(calibrated_?"KANTEL OM TE RICHTEN":"HOUD RECHTOP"):"KRACHT",White,2,true);
    if(aiming||result)
        g.textCentered(CX,423,aiming?"TIK OM TE SCHIETEN":"TIK VOOR VOLGENDE",White,2,true);
    g.clearClip();
}
}
