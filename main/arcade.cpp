// Echo adapts the game in PartiallyFrozen/tilt-a-tron (LICENSE.upstream).
#include "arcade.h"
#include "content.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace kt {
namespace {
using wc::Gfx;
using wc::rgb;
constexpr int CX=Gfx::CX;
constexpr auto Ink=rgb(42,24,24), Cream=rgb(255,239,210), Gold=rgb(255,196,105);
constexpr int EchoInner=90,EchoOuter=225,EchoHub=76,EchoGap=6;
constexpr auto EchoDark=rgb(8,10,16), EchoHubFace=rgb(18,22,32);
constexpr auto EchoText=rgb(242,249,250), EchoFeedback=rgb(163,180,198);
// Clockwise from the top: green, red, blue, yellow. Each pad has a face,
// a dark outside bevel, and a brighter inside lip, in both states.
struct EchoPadColors { wc::Color face, outer, inner; };
constexpr EchoPadColors EchoPads[4][2]={
    {{rgb(16,60,35),rgb(10,38,25),rgb(28,94,52)}, {rgb(58,220,112),rgb(36,157,77),rgb(141,245,171)}},
    {{rgb(77,23,29),rgb(48,15,23),rgb(119,34,41)}, {rgb(255,65,78),rgb(180,42,52),rgb(255,151,154)}},
    {{rgb(17,41,71),rgb(11,28,51),rgb(31,67,103)}, {rgb(69,142,255),rgb(41,95,190),rgb(145,194,255)}},
    {{rgb(71,57,20),rgb(44,34,14),rgb(109,86,24)}, {rgb(255,205,58),rgb(186,143,39),rgb(255,235,141)}}
};
constexpr struct { ArcadeGame game; const char *name; } PickerGames[]={
    {ArcadeGame::Maze,"KNIKKERS"}, {ArcadeGame::Echo,"ECHO"},
};
constexpr int PickerTop=92, PickerWidth=294, PickerHeight=50, PickerStride=60;

int pickerWidth(ArcadeGame) {
    return PickerWidth;
}

bool inside(int x,int y,int left,int top,int width,int height) {
    return x>=left&&x<left+width&&y>=top&&y<top+height;
}

void pill(Gfx &g,int x,int y,int w,int h,wc::Color color) {
    g.fillCircle(x+h/2,y+h/2,h/2,color);
    g.fillCircle(x+w-h/2,y+h/2,h/2,color);
    g.fillRect(x+h/2,y,w-h,h,color);
}

constexpr int square(int x) { return x*x; }
int echoDirection(int dx,int dy) {
    if(std::abs(dy)>std::abs(dx))return dy<0?0:2;
    return dx>0?1:3;
}

int echoPad(int x,int y) {
    const int dx=2*x-(Gfx::W-1),dy=2*y-(Gfx::H-1);
    const int d2=square(dx)+square(dy);
    // Positions use half-pixel units so the dial is symmetric on the even-sized panel.
    if(d2<square(2*EchoInner)||d2>square(2*EchoOuter)||
       std::abs(std::abs(dx)-std::abs(dy))<3*EchoGap)return -1;
    return echoDirection(dx,dy);
}

unsigned discCoverage(int d2,int radius) {
    const int r=2*radius;
    if(d2<=square(r-1))return 255;
    if(d2>=square(r+1))return 0;
    return unsigned((square(r+1)-d2)*255/(4*r));
}

wc::Color mix(wc::Color under,wc::Color over,unsigned coverage) {
    if(!coverage)return under;
    if(coverage==255)return over;
    under=wc::Color(under>>8|under<<8);
    over=wc::Color(over>>8|over<<8);
    auto channel=[&](int shift,int mask) {
        return ((((under>>shift)&mask)*(255-coverage)+((over>>shift)&mask)*coverage+127)/255)<<shift;
    };
    const unsigned color=channel(11,31)|channel(5,63)|channel(0,31);
    return wc::Color(color>>8|color<<8);
}

}

uint32_t Arcade::randomValue() {
    rng_^=rng_<<13;
    rng_^=rng_>>17;
    rng_^=rng_<<5;
    return rng_;
}

unsigned Arcade::random(unsigned limit) {
    return randomValue()%limit;
}

void Arcade::start(ArcadeGame game,uint32_t seed) {
    game_=game;
    rng_=seed?seed:1;
    sound_=NoClip;
    dirty_=firstFrame_=true;
    echo_={};
    echo_.lit=-1;
}

uint16_t Arcade::takeSound() {
    const uint16_t clip=sound_;
    sound_=NoClip;
    return clip;
}

uint16_t Arcade::musicClip() const {
    switch(game_) {
    case ArcadeGame::Echo:
        // Keep both the demonstration and the player's answers clear of the music.
        return echo_.phase==EchoPhase::Ready || echo_.phase==EchoPhase::Lost
            ? echoMusicClip : NoClip;
    case ArcadeGame::Maze: return mazeMusicClip;
    }
    return NoClip;
}

bool Arcade::roundInProgress() const {
    switch(game_) {
    case ArcadeGame::Echo:
        // Between sequences, the next round starts when its first note plays.
        return echo_.phase==EchoPhase::Input || echo_.phase==EchoPhase::Good ||
            (echo_.phase==EchoPhase::Show && (echo_.score==0 || echo_.index>=0));
    case ArcadeGame::Maze: return false; // The marble board is managed by Maze.
    }
    return false;
}

void Arcade::echoRound() {
    echo_.pattern[echo_.length++]=uint8_t(random(4));
    echo_.index=-1;
    echo_.lit=-1;
    echo_.time=0.55f;
    echo_.phase=EchoPhase::Show;
}

void Arcade::echoStep(float dt) {
    auto &e=echo_;
    if(e.lightTime>0 && (e.lightTime-=dt)<=0) {
        e.lit=-1;
        dirty_=true;
    }
    if(e.phase==EchoPhase::Ready || e.phase==EchoPhase::Lost || (e.time-=dt)>0)return;
    dirty_=true;
    if(e.phase==EchoPhase::Show) {
        if(++e.index==e.length) {
            e.phase=EchoPhase::Input;
            e.index=0;
            e.time=5;
        } else {
            e.time=std::max(0.44f,0.82f-0.037f*(e.length-1));
            e.lightTime=e.time*0.57f;
            e.lit=e.pattern[e.index];
            sound_=echoClips[e.lit];
        }
    } else if(e.phase==EchoPhase::Good) {
        if(e.length==int(sizeof e.pattern)) {
            e.phase=EchoPhase::Lost;
            return;
        }
        echoRound();
    } else {
        e.phase=EchoPhase::Lost;
        e.lit=e.pattern[e.index];
        e.lightTime=0.9f;
        sound_=arcadeMissClip;
    }
}

void Arcade::echoTap(int x,int y) {
    auto &e=echo_;
    if(e.phase==EchoPhase::Ready || e.phase==EchoPhase::Lost) {
        e={};
        echoRound();
        dirty_=true;
        return;
    }
    if(e.phase!=EchoPhase::Input)return;
    const int pad=echoPad(x,y);
    if(pad<0)return;
    dirty_=true;
    if(pad!=e.pattern[e.index]) {
        e.phase=EchoPhase::Lost;
        e.lit=e.pattern[e.index];
        e.lightTime=0.9f;
        sound_=arcadeMissClip;
        return;
    }
    e.lit=pad;
    e.lightTime=0.21f;
    sound_=echoClips[pad];
    e.time=5;
    if(++e.index==e.length) {
        e.phase=EchoPhase::Good;
        e.time=0.8f;
        e.score=e.length;
    }
}

void Arcade::step(float dt) {
    dt=std::clamp(dt,0.0f,0.05f);
    if(game_==ArcadeGame::Echo)echoStep(dt);
}

void Arcade::tap(int x,int y) {
    if(game_==ArcadeGame::Echo)echoTap(x,y);
}

void Arcade::drawEcho(Gfx &g) const {
    const bool good=echo_.phase==EchoPhase::Good;
    const wc::Color ring=good?Gold:rgb(57,67,86);
    auto *pixels=g.pixels();
    for(int y=0;y<Gfx::H;++y) {
        const int dy=2*y-(Gfx::H-1), yy=square(dy), ay=std::abs(dy);
        for(int x=0;x<Gfx::W;++x) {
            const int dx=2*x-(Gfx::W-1), ax=std::abs(dx), d2=square(dx)+yy;
            wc::Color color=EchoDark;
            if(d2<square(2*EchoHub+1)) {
                color=mix(EchoDark,ring,discCoverage(d2,EchoHub));
                color=mix(color,EchoHubFace,discCoverage(d2,EchoHub-4));
            } else if(d2>=square(2*EchoInner-1)&&d2<square(2*EchoOuter+1)) {
                const int pad=echoDirection(dx,dy);
                const auto &shade=EchoPads[pad][echo_.lit==pad];
                const auto paint=d2>square(2*(EchoOuter-6))?shade.outer:
                                 d2<square(2*(EchoInner+6))?shade.inner:shade.face;
                const unsigned gap=unsigned(std::clamp((std::abs(ax-ay)-3*EchoGap+1)*85,0,255));
                const unsigned edge=std::min(discCoverage(d2,EchoOuter),255-discCoverage(d2,EchoInner));
                color=mix(EchoDark,paint,std::min(gap,edge));
            } else if(d2>=square(2*230-1)&&d2<square(2*232+1)) {
                const auto edge=std::min(discCoverage(d2,232),255-discCoverage(d2,230));
                color=mix(EchoDark,rgb(39,45,56),edge);
            } else if(d2>=square(2*232+1)) {
                color=wc::colors::black;
            }
            *pixels++=color;
        }
    }
    g.markAllDirty();

    char round[6];
    std::snprintf(round,sizeof(round),"%u",unsigned(echo_.length));
    const bool ready=echo_.phase==EchoPhase::Ready;
    const int scale=ready?4:echo_.length<100?8:6;
    g.textCentered(CX,CX,ready?"ECHO":round,EchoText,scale,true);
    if(good)g.textCentered(CX,CX+44,"GOED ZO!",EchoFeedback,2,true);
}

void Arcade::draw(Gfx &g) const {
    if(game_==ArcadeGame::Echo) {
        drawEcho(g);
        return;
    }
    g.clear(Ink);
}

void Arcade::drawPicker(Gfx &g) {
    g.clear(Ink);
    g.textCentered(CX,55,"SPEELTUIN",Gold,4,true);
    int y=PickerTop;
    for(const auto &row:PickerGames) {
        const int width=pickerWidth(row.game), left=CX-width/2;
        pill(g,left,y,width,PickerHeight,rgb(93,49,45));
        g.text(left+66,y+15,row.name,Cream,3,true);
        const int x=left+34,cy=y+PickerHeight/2;
        if(row.game==ArcadeGame::Maze) {
            g.fillCircle(x,cy,15,rgb(167,193,204));
            g.fillCircle(x-4,cy-5,6,Cream);
        } else if(row.game==ArcadeGame::Echo) {
            for(int j=0;j<4;++j)g.fillCircle(x+(j%2?7:-7),cy+(j/2?7:-7),5,EchoPads[j][1].face);
        }
        y+=PickerStride;
    }
}

bool Arcade::pick(int x,int y,ArcadeGame &game) {
    int top=PickerTop;
    for(const auto &row:PickerGames) {
        const int width=pickerWidth(row.game);
        if(inside(x,y,CX-width/2,top,width,PickerHeight)) {
            game=row.game;
            return true;
        }
        top+=PickerStride;
    }
    return false;
}

ArcadeGame Arcade::randomGame(uint32_t random) {
    return PickerGames[random % (sizeof PickerGames / sizeof PickerGames[0])].game;
}

}
