// Echo and Hoops adapt the games in PartiallyFrozen/tilt-a-tron (LICENSE.upstream).
// Flappy Bird uses newly drawn artwork and a short, forgiving course for the watch.
#include "arcade.h"
#include "arcade_art.h"
#include "audio_decode.h"
#include "pixel_ui.h"
#include "ui.h"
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
constexpr auto Ink=seaside::ink, Cream=seaside::cream, Gold=seaside::sun;
constexpr int HoopsTravel=87, HoopsRimY=174;
constexpr int HoopsFeetY=388, HoopsLaunchY=HoopsFeetY-91;
constexpr int HoopsBallRadius=15;
constexpr float HoopsFlightTime=0.58f;
constexpr float HoopsResultTime=0.8f;
constexpr int HoopsMinPowerMs=520, HoopsMaxPowerMs=780, HoopsFullPowerMs=1150;
constexpr int HoopsRimReachMs=440;
constexpr int HoopsAirballsPerChant=3;
constexpr auto HoopsNight=Ink, HoopsLight=Cream, HoopsMint=seaside::glass;
// In the same order as the Pixelcore shooter plates.
struct HoopsLook { wc::Color skin, shade; const char *number; };
constexpr HoopsLook HoopsRoster[]={
    {rgb(150,91,62),rgb(100,58,43),"7"},
    {rgb(224,167,113),rgb(154,95,67),"10"},
    {rgb(249,194,149),rgb(173,112,89),"23"},
};
constexpr int HoopsRosterSize=sizeof HoopsRoster/sizeof HoopsRoster[0];
int hoopsWindow(int score) { return std::max(25,32-score); }
constexpr int BirdX=134, BirdStartY=230, BirdRadius=13;
// At BirdX the round panel begins below the top of the framebuffer.
constexpr int FlightCeiling=24, GroundY=380;
constexpr int GateWidth=62, GateSpacing=152, RimOverhang=3, RimHeight=21;
constexpr int SeedLead=36, SeedPickupRadius=BirdRadius+12, TurboLength=5;
constexpr float TurboSteerSpeed=420, SeedBobStep=.10f;
constexpr int SeedBob[]={0,-2,-4,-6,-4,-2,0,2,4,6,4,2};
constexpr int SeedBobSteps=sizeof SeedBob/sizeof SeedBob[0];
constexpr float SeedBobPeriod=SeedBobStep*SeedBobSteps;
constexpr auto TurboCyan=rgb(117,250,231), TurboBlue=rgb(36,155,188);
constexpr float CrashTime=0.35f;
constexpr float WingStrokeTime=0.09f;
constexpr FlightTheme FlightThemes[]={FlightTheme::Day,FlightTheme::Sunset,FlightTheme::Night};
constexpr int EchoInner=90,EchoOuter=225,EchoGap=6;
constexpr auto EchoText=Cream, EchoFeedback=seaside::glass;
constexpr struct { ArcadeGame game; Label label; } PickerGames[]={
    {ArcadeGame::Maze,Marbles}, {ArcadeGame::Echo,EchoName}, {ArcadeGame::Hoops,HoopsName},
    {ArcadeGame::Flappy,FlightName}, {ArcadeGame::GrandPrix,RaceName}, {ArcadeGame::Horse,HorseName},
};
constexpr int PickerWidth=150, PickerHeight=98;
constexpr int pickerX(int i) { return CX+(i%2?80:-80); }
constexpr int pickerY(int i) { return 130+105*(i/2); }

bool inside(int x,int y,int left,int top,int width,int height) {
    return x>=left&&x<left+width&&y>=top&&y<top+height;
}

wc::Color mix(wc::Color under,wc::Color over,unsigned coverage);

// Scan-convert on the art grid; the upper left of each lobe faces the key.
void pixelLobe(Gfx &g,int x,int y,int rx,int ry,int cell,wc::Color shade,wc::Color light) {
    for(int row=-ry;row<=ry;++row) {
        int edge=rx;
        while(edge*edge*ry*ry+row*row*rx*rx>rx*rx*ry*ry)--edge;
        const int lit=(shade!=light && row<1)?edge+1:0;
        g.fillRect(x-edge*cell,y+row*cell,lit*cell,cell,light);
        g.fillRect(x+(lit-edge)*cell,y+row*cell,(2*edge+1-lit)*cell,cell,shade);
    }
}

enum class BirdWing { Up, Level, Down };

void bird(Gfx &g,int x,int y,int cell,BirdWing wing=BirdWing::Level) {
    constexpr char body[][17]={
        "......######....",
        "....##GGGGGG#...",
        "...#GGGGGGC#G#..",
        "..#GGGGGGG##G#..",
        "###GGGGGGGGGBB#.",
        "#OGGGGGGGGGGBBB#",
        ".##GGGGCCCC####.",
        "...#GGCCCCCC#...",
        "....#CCCCCC#....",
        ".....######.....",
    };
    // Keep the shoulder fixed as the wingtip sweeps past the tail.
    constexpr char wings[][9][11]={
        {
            ".OO.......",
            ".OWO......",
            "..OWO.....",
            "..OWWO....",
            "...OWWOOO.",
            "....OWWWWW",
            ".....OOOO.",
        },
        {
            "", "", "", "",
            "......OOO.",
            ".....OWWWW",
            "......OOO.",
        },
        {
            "", "", "", "",
            "......OOO.",
            "....OWWWWW",
            "...OWWWWO.",
            "..OWWWOO..",
            ".OOOOO....",
        },
    };
    constexpr char shades[]="#GCBOW";
    constexpr wc::Color colors[]={
        rgb(53,34,40), rgb(255,200,82), rgb(255,239,197),
        rgb(249,125,68), rgb(195,103,43), rgb(232,150,56),
    };
    auto drawRows=[&](const auto &rows,int left,int top) {
        int row=top;
        for(const auto &pixels:rows) {
            for(int col=0;pixels[col];) {
                const int start=col;
                const char shade=pixels[col++];
                while(pixels[col]==shade)++col;
                if(const char *color=std::strchr(shades,shade))
                    g.fillRect(x+(left+start)*cell,y+row*cell,(col-start)*cell,cell,colors[color-shades]);
            }
            ++row;
        }
    };
    drawRows(body,-8,-5);
    drawRows(wings[int(wing)],-9,-5);
}

struct SkyStop { int y; wc::Color color; };
constexpr SkyStop DaySky[]={
    {0,rgb(75,150,185)}, {130,rgb(103,182,204)},
    {257,rgb(159,216,218)}, {GroundY,rgb(239,234,189)},
};
constexpr SkyStop SunsetSky[]={
    {0,rgb(52,46,99)}, {128,rgb(114,65,123)}, {234,rgb(202,108,129)},
    {GroundY,rgb(255,198,139)},
};
constexpr SkyStop NightSky[]={
    {0,rgb(13,20,46)}, {120,rgb(23,34,72)},
    {228,rgb(45,64,108)}, {GroundY,rgb(91,131,153)},
};
void flightSky(Gfx &g,const SkyStop (&stops)[4]) {
    for(int i=0;i<3;++i) {
        const auto &top=stops[i], &bottom=stops[i+1];
        for(int y=top.y;y<bottom.y;y+=8) {
            const auto color=mix(top.color,bottom.color,unsigned((y-top.y)*255/(bottom.y-top.y)));
            g.fillRect(0,y,Gfx::W,std::min(8,bottom.y-y),color);
        }
    }
}

void nightStars(Gfx &g) {
    struct Star { int x, y; bool bright; };
    constexpr Star stars[]={
        {54,176,false},{83,212,false},{108,150,false},{126,248,false},
        {150,132,true},{171,191,false},{190,118,false},{204,167,false},
        {219,214,true},{246,150,false},{263,104,false},{281,132,true},
        {300,178,false},{318,222,false},{336,160,false},{365,205,false},
        {387,158,true},{406,238,false},{73,246,false},{98,286,false},
        {130,305,false},{300,286,false},{356,306,false},{411,282,false},
        {273,236,true},{143,212,false},
    };
    constexpr auto Dim=rgb(111,144,178), Bright=rgb(179,205,218);
    for(const auto &star:stars) {
        if(star.bright) {
            g.fillRect(star.x,star.y-2,2,6,Bright);
            g.fillRect(star.x-2,star.y,6,2,Bright);
        } else g.fillRect(star.x,star.y,2,2,Dim);
    }
}

struct CanalColors {
    wc::Color disc, discShade, cloud, cloudShade, ridge, bank, wall, roof, window, water, ripple;
};
constexpr CanalColors CanalPalettes[]={
    {rgb(255,242,186),rgb(252,219,153),rgb(225,239,213),rgb(177,215,200),
     rgb(143,191,169),rgb(96,155,136),rgb(137,168,142),rgb(89,133,126),
     rgb(225,214,159),rgb(82,153,155),rgb(130,190,175)},
    {rgb(255,225,164),rgb(252,173,116),rgb(235,154,146),rgb(182,108,135),
     rgb(163,110,133),rgb(118,81,112),rgb(158,104,121),rgb(104,73,109),
     rgb(249,194,133),rgb(112,87,121),rgb(177,124,141)},
    {rgb(232,234,199),rgb(170,191,180),rgb(65,90,132),rgb(56,77,114),
     rgb(62,107,130),rgb(45,78,101),rgb(60,94,113),rgb(40,70,94),
     rgb(228,185,112),rgb(45,82,107),rgb(76,121,140)},
};

void flightCloud(Gfx &g,int x,int y,int w,const CanalColors &c) {
    g.fillRect(x+w/3,y,w/4,4,c.cloud);
    g.fillRect(x+w/4,y+4,w/2,6,c.cloud);
    g.fillRect(x+10,y+10,w-22,6,c.cloud);
    g.fillRect(x,y+16,w,4,c.cloud);
    g.fillRect(x+12,y+20,w-32,4,c.cloudShade);
    g.fillRect(x+w/2,y+26,w/3,2,c.cloudShade);
}

constexpr int CanalShore=344, SceneryRepeat=512;

void canalHouse(Gfx &g,int x,int top,int width,bool lit,const CanalColors &c) {
    for(int step=0;step<3;++step) {
        const int inset=8-step*4;
        g.fillRect(x+inset,top+step*4,width-2*inset,4,c.roof);
    }
    g.fillRect(x,top+12,width,CanalShore-top-12,c.wall);
    g.fillRect(x+width-6,top+12,6,CanalShore-top-12,c.roof);
    g.fillRect(x+5,top+18,5,7,lit?c.window:c.roof);
    g.fillRect(x+width-15,top+18,5,7,c.roof);
}

void canalMill(Gfx &g,int x,const CanalColors &c) {
    for(int y=292;y<CanalShore;y+=4) {
        const int width=9+(y-292)/8;
        g.fillRect(x-width,y,width*2,4,c.wall);
        g.fillRect(x+width/2,y,width-width/2,4,c.roof);
    }
    g.fillRect(x-8,286,16,6,c.roof);
    g.fillRect(x-3,282,6,4,c.roof);
    g.fillRect(x-3,318,6,8,c.window);
    // Stepped sails, with the fabric offset from each spar.
    for(int span=0;span<28;span+=4) {
        for(int direction:{-1,1}) {
            const int dx=direction*span,dy=direction*(span/2);
            g.fillRect(x+dx,290+dy,4,4,c.roof);
            g.fillRect(x+dx,286+dy,4,4,c.wall);
            g.fillRect(x-dy,290+dx,4,4,c.roof);
            g.fillRect(x-dy+4,290+dx,4,4,c.wall);
        }
    }
    g.fillRect(x-2,288,6,6,c.roof);
}

void flightLandscape(Gfx &g,FlightTheme theme,int scroll) {
    const bool night=theme==FlightTheme::Night, sunset=theme==FlightTheme::Sunset;
    const auto &c=CanalPalettes[int(theme)];
    flightSky(g,night?NightSky:sunset?SunsetSky:DaySky);
    if(night)nightStars(g);
    const int discY=night?126:sunset?239:155, discSize=sunset?23:night?12:15;
    pixelLobe(g,346,discY,discSize,discSize,2,c.discShade,c.disc);
    if(night) {
        g.fillRect(338,119,6,4,c.discShade);
        g.fillRect(352,129,8,4,c.discShade);
    }
    constexpr int Ridge[]={302,290,278,266,256,254,272,284,292,300,292,282,269,282,290,298,302};
    for(int tile=0;tile<=SceneryRepeat;tile+=SceneryRepeat) {
        const int far=tile-scroll/16*2;
        flightCloud(g,far+18,144,142,c);
        flightCloud(g,far+187,192,86,c);
        flightCloud(g,far+318,218,156,c);
        for(int i=0;i<16;++i) {
            for(int step=0;step<4;++step) {
                const int top=(Ridge[i]+(Ridge[i+1]-Ridge[i])*step/4)&~1;
                g.fillRect(far+i*32+step*8,top,8,CanalShore-top,c.ridge);
            }
        }
    }
    for(int tile=0;tile<=SceneryRepeat;tile+=SceneryRepeat) {
        const int mid=tile-(scroll/8*2)%SceneryRepeat;
        for(int i=0;i<8;++i) {
            const int top=326-(i%3)*4;
            g.fillRect(mid+i*64,top,64,CanalShore-top,c.bank);
        }
        canalMill(g,mid+175,c);
        canalHouse(g,mid+42,294,32,true,c);
        canalHouse(g,mid+76,306,26,false,c);
        canalHouse(g,mid+317,302,28,false,c);
        canalHouse(g,mid+350,288,36,true,c);
        canalHouse(g,mid+389,298,28,true,c);
    }
    g.fillRect(0,CanalShore,Gfx::W,GroundY-CanalShore,c.water);
    g.fillRect(0,CanalShore,Gfx::W,4,c.bank);
    for(int tile=0;tile<=SceneryRepeat;tile+=SceneryRepeat) {
        const int near=tile-(scroll/4*2)%SceneryRepeat;
        for(int i=0;i<12;++i)
            g.fillRect(near+42*i,352+(i*11)%24/2*2,12+i%4*6,2,c.ripple);
    }
}

struct GroundStyle {
    wc::Color mortar, edge, lip, grass, lightBrick, brick, darkBrick;
};
constexpr GroundStyle DayGround={
    rgb(79,94,81),rgb(39,77,65),rgb(190,217,120),rgb(116,166,87),
    rgb(187,157,113),rgb(152,126,97),rgb(124,107,89),
};
constexpr GroundStyle SunsetGround={
    rgb(79,47,63),rgb(63,39,62),rgb(241,164,103),rgb(164,103,87),
    rgb(164,105,90),rgb(130,79,80),rgb(105,65,75),
};
constexpr GroundStyle NightGround={
    rgb(22,39,58),rgb(14,32,49),rgb(104,161,151),rgb(54,99,104),
    rgb(67,97,111),rgb(50,76,93),rgb(37,60,78),
};

void flightGround(Gfx &g,FlightTheme theme) {
    const auto &style=theme==FlightTheme::Sunset?SunsetGround:
                      theme==FlightTheme::Night?NightGround:DayGround;
    g.fillRect(0,GroundY,Gfx::W,Gfx::H-GroundY,style.mortar);
    for(int row=0,y=GroundY+16;y<Gfx::H;++row,y+=16) {
        for(int column=0,x=-24*(row%2);x<Gfx::W;++column,x+=48) {
            const auto body=(column+row*2)%3==0?style.darkBrick:style.brick;
            g.fillRect(x,y,46,14,body);
            g.fillRect(x+2,y,42,2,style.lightBrick);
        }
    }
    g.fillRect(0,GroundY,Gfx::W,2,style.edge);
    g.fillRect(0,GroundY+2,Gfx::W,4,style.lip);
    g.fillRect(0,GroundY+6,Gfx::W,10,style.grass);
    for(int x=0;x<Gfx::W;x+=32) {
        g.fillRect(x+8,GroundY+10,14,4,style.lip);
        g.fillRect(x+20,GroundY+16,8,4,style.grass);
    }
}

struct PipeColors { wc::Color ink, ceramic, key, shade, brass; };
constexpr PipeColors DayPipes={
    rgb(24,62,54),rgb(56,139,92),rgb(175,223,135),rgb(29,88,72),rgb(255,205,126),
};
constexpr PipeColors SunsetPipes={
    rgb(64,39,67),rgb(174,88,77),rgb(246,165,109),rgb(108,60,82),rgb(255,220,150),
};
constexpr PipeColors NightPipes={
    rgb(12,34,52),rgb(43,111,113),rgb(121,188,168),rgb(26,69,88),rgb(238,182,104),
};

void pipeSection(Gfx &g,int x,int y,int width,int height,const PipeColors &colors) {
    // Sample the response of the cylinder to a key from the upper left.
    constexpr int Response[]={-96,30,165,116,69,27,0,-66,-128,-207};
    g.fillRect(x,y,width,height,colors.ink);
    for(int i=0;i<10;++i) {
        const int left=2+i*(width-4)/10,right=2+(i+1)*(width-4)/10;
        const int light=Response[i];
        const auto color=mix(colors.ceramic,light<0?colors.shade:colors.key,unsigned(std::abs(light)));
        g.fillRect(x+left,y+2,right-left,height-4,color);
    }
}

void pipeCollar(Gfx &g,int x,int y,const PipeColors &colors) {
    constexpr int Width=GateWidth+2*RimOverhang;
    pipeSection(g,x,y,Width,RimHeight,colors);
    g.fillRect(x+3,y+2,Width-6,3,colors.key);
    g.fillRect(x+3,y+RimHeight-5,Width-6,3,colors.shade);
    for(int bolt:{8,Width-13}) {
        g.fillRect(x+bolt,y+8,5,6,colors.ink);
        g.fillRect(x+bolt,y+8,4,3,colors.brass);
    }
}

void flightPipe(Gfx &g,int x,int upper,int lower,const PipeColors &colors) {
    pipeSection(g,x,-3,GateWidth,upper-RimHeight+6,colors);
    pipeSection(g,x,lower+RimHeight-3,GateWidth,GroundY-lower-RimHeight+6,colors);
    g.fillRect(x+2,upper-RimHeight-7,GateWidth-4,5,colors.shade);
    g.fillRect(x+2,lower+RimHeight,GateWidth-4,5,colors.shade);
    pipeCollar(g,x-RimOverhang,upper-RimHeight,colors);
    pipeCollar(g,x-RimOverhang,lower,colors);
}

int flightSeedY(int center,float time) {
    return center+SeedBob[std::min(int(time/SeedBobStep),SeedBobSteps-1)];
}

void flightSeed(Gfx &g,int x,int y,float time) {
    pixelLobe(g,x,y+1,4,5,2,rgb(81,43,59),rgb(81,43,59));
    pixelLobe(g,x,y,3,4,2,rgb(224,116,53),Gold);
    g.fillRect(x-4,y-5,4,3,Cream);
    g.fillRect(x+1,y+1,2,5,rgb(162,75,56));
    g.fillRect(x,y-11,4,3,TurboBlue);
    g.fillRect(x+3,y-14,6,4,TurboCyan);
    const bool shimmer=int(time/SeedBobStep)%4<2;
    const int sparkX=x+(shimmer?14:-15),sparkY=y+(shimmer?-9:7);
    g.fillRect(sparkX-3,sparkY,8,2,Cream);
    g.fillRect(sparkX,sparkY-3,2,8,Cream);
}

void flightTurboTrail(Gfx &g,int x,int y,float time,float speed) {
    const int frame=int(time*30);
    for(int i=0;i<5;++i) {
        const int distance=24+(frame*8+i*14)%70;
        const int trailY=y+(i-2)*8-int(speed*distance/800);
        const int trailX=x-distance;
        g.fillRect(trailX-20,trailY,22,3,TurboBlue);
        g.fillRect(trailX-11,trailY,13,2,i%2?Cream:TurboCyan);
    }
    if(time<.30f) {
        const int spread=17+int(time*82);
        for(int side:{-1,1}) {
            g.fillRect(x-4,y+side*spread,8,3,TurboCyan);
            g.fillRect(x+side*spread,y-4,3,8,Gold);
        }
    }
}

void flightTurboHud(Gfx &g,int pipes) {
    pixelui::hud(g,CX-45,112,90,31,TurboCyan);
    g.textCentered(CX,121,"TURBO",TurboCyan,1,true);
    for(int i=0;i<TurboLength;++i)
        g.fillRect(CX-34+i*14,129,12,5,i<pipes?TurboCyan:TurboBlue);
}

void flightScore(Gfx &g,int score) {
    constexpr uint16_t Digits[]={
        0b111'101'101'101'111, 0b010'110'010'010'111,
        0b111'001'111'100'111, 0b111'001'111'001'111,
        0b101'101'111'001'001, 0b111'100'111'001'111,
        0b111'100'111'101'111, 0b111'001'001'001'001,
        0b111'101'111'101'111, 0b111'101'111'001'111,
    };
    char points[12];
    const int count=std::snprintf(points,sizeof(points),"%u",unsigned(score));
    constexpr int Cell=6, Advance=24, Top=67;
    const int digitsWidth=(count-1)*Advance+3*Cell;
    const int width=std::max(88,digitsWidth+24),left=CX-digitsWidth/2;
    pixelui::hud(g,CX-width/2,44,width,64,Gold);
    g.textCentered(CX,60,"SCORE",Gold,1,true);
    for(int i=0;i<count;++i) {
        const auto digit=Digits[points[i]-'0'];
        for(int row=0;row<5;++row)
            for(int col=0;col<3;++col)
                if(digit&(1u<<(14-row*3-col)))
                    g.fillRect(left+i*Advance+col*Cell,Top+row*Cell,Cell,Cell,Cream);
    }
}

void flightCrash(Gfx &g,float progress) {
    constexpr auto Coral=seaside::coral;
    auto *pixels=g.pixels();
    for(int i=0;i<Gfx::W*Gfx::H;++i) {
        const auto color=wc::Color(pixels[i]>>8|pixels[i]<<8);
        const auto dim=(color&0xf7de)>>1; // Halve each RGB565 channel independently.
        pixels[i]=wc::Color(dim>>8|dim<<8);
    }

    // Jolt the whole scene sideways, then let it snap back before retry.
    const float jolt=std::min(1.0f,2.5f*progress);
    const int offset=int(14*(1-jolt)*(1-3*jolt));
    if(offset) {
        const int shift=std::abs(offset);
        const bool right=offset>0;
        for(int row=0;row<Gfx::H;++row) {
            auto *line=pixels+row*Gfx::W;
            const auto edge=line[right?0:Gfx::W-1];
            std::memmove(line+(right?shift:0),line+(right?0:shift),
                         (Gfx::W-shift)*sizeof(*line));
            std::fill_n(line+(right?0:Gfx::W-shift),shift,edge);
        }
    }
    g.markAllDirty();

    pixelui::hud(g,CX-106,181,212,90,Coral);
    g.textCentered(CX,212,"BOTS!",Coral,5,true);
    if(progress>=1)g.textCentered(CX,249,"TIK OPNIEUW",Cream,2,true);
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

void hoopsNet(Gfx &g,int sway) {
    constexpr int Top=HoopsRimY+3, Bottom=214;
    constexpr auto Cord=rgb(217,222,198), CordShade=rgb(111,145,143);
    for(int x=-30;x<=30;x+=12) {
        g.line(CX+x,Top,CX+x*2/3+sway,Bottom,Cord);
        if(x<30) {
            g.line(CX+x,Top,CX+(x+12)*2/3+sway,Bottom,CordShade);
            g.line(CX+x+12,Top,CX+x*2/3+sway,Bottom,CordShade);
        }
    }
    g.fillRect(CX-20+sway,Bottom,41,2,Cord);
    g.fillRect(CX-35,HoopsRimY-2,70,6,rgb(134,53,38));
    g.fillRect(CX-32,HoopsRimY-4,64,4,rgb(240,110,63));
    g.fillRect(CX-29,HoopsRimY-4,24,2,rgb(255,172,111));
}

void hoopsPlayer(Gfx &g,int x,int reach,int look) {
    const auto &player=HoopsRoster[look];
    constexpr int Feet=HoopsFeetY, ElbowY=Feet-53;
    const int handY=HoopsLaunchY+9-reach;
    for(int side:{-1,1}) {
        const int elbow=x+side*24, hand=x+side*(14-reach/5);
        g.fillCircle(elbow,ElbowY,6,player.shade);
        for(int stroke=-4;stroke<=4;++stroke)
            g.line(elbow+stroke,ElbowY,hand+stroke,handY,stroke<2?player.skin:player.shade);
        g.fillRect(hand-4,handY-4,8,8,player.skin);
    }
    drawArcadeArt(g,hoopsShooters[look],x-CX,Feet-96);
    g.textCentered(x,Feet-40,player.number,HoopsLight,2,true);
}

void hoopsBall(Gfx &g,int x,int y) {
    drawArcadeArt(g,hoopsBallArt,x-CX,y-CX);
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

uint8_t Arcade::randomPlayer() {
    // Use the high half: xorshift's low bits are weak for small seeds.
    return uint8_t((randomValue()>>16)%HoopsRosterSize);
}

uint8_t Arcade::nextPlayer() {
    // Pick one of the other two so every attempt visibly changes shooter.
    return uint8_t((hoops_.player+1+randomValue()%(HoopsRosterSize-1))%HoopsRosterSize);
}

void Arcade::start(ArcadeGame game,uint32_t seed) {
    game_=game;
    rng_=seed?seed:1;
    sound_=NoClip;
    dirty_=firstFrame_=true;
    echo_={};
    echo_.lit=-1;
    echoPressedPad_=-1;
    echoPadHeld_=false;
    hoops_={Shot::Aim,0,float(CX-HoopsTravel),0,1,0,0,ShotResult::OffTarget,0};
    if(game_==ArcadeGame::Hoops)hoops_.player=randomPlayer();
    bird_={};
    if(game_==ArcadeGame::Horse) {
        if(!nextHorseWeather_)nextHorseWeather_=HorseWeather((seed/3)%3);
        prepareRide();
    }
    if(game_==ArcadeGame::Flappy)prepareFlight();
    if(game_==ArcadeGame::GrandPrix)grandPrix_.start(seed);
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
    case ArcadeGame::Hoops: return hoopsMusicClip;
    case ArcadeGame::Flappy: return bird_.phase==Flight::Flying ? flappyMusicClip : NoClip;
    case ArcadeGame::GrandPrix: return grandPrix_.moving() ? raceMusicClip : NoClip;
    case ArcadeGame::Maze: return mazeMusicClip;
    case ArcadeGame::Horse: return horse_.stopped ? NoClip : horseMusicClip;
    }
    return NoClip;
}

bool Arcade::roundInProgress() const {
    switch(game_) {
    case ArcadeGame::Echo:
        // Between sequences, the next round starts when its first note plays.
        return echo_.phase==EchoPhase::Input || echo_.phase==EchoPhase::Good ||
            (echo_.phase==EchoPhase::Show && (echo_.score==0 || echo_.index>=0));
    case ArcadeGame::Hoops: return hoops_.phase!=Shot::Aim;
    case ArcadeGame::Flappy:
        return bird_.phase==Flight::Flying ||
            (bird_.phase==Flight::Crashed && bird_.time<CrashTime);
    case ArcadeGame::GrandPrix: return grandPrix_.roundInProgress();
    case ArcadeGame::Horse: return !horse_.stopped || horse_.resultTime<0.6f;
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
    if(echoPressedPad_>=0 && echoPressPresented_) {
        echoPressTime_=std::max(0.0f,echoPressTime_-dt);
        if(!echoPadHeld_ && echoPressTime_==0) {
            echoPressedPad_=-1;
            dirty_=true;
        }
    }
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

void Arcade::pressEchoPad(int x,int y) {
    if(game_!=ArcadeGame::Echo)return;
    echoPhaseAtPress_=echo_.phase;
    if(echo_.phase==EchoPhase::Show || echo_.phase==EchoPhase::Good)return;
    const int pad=echoPad(x,y);
    if(pad<0)return;
    echoPressedPad_=pad;
    echoPadHeld_=true;
    echoPressPresented_=false;
    dirty_=true;
}

void Arcade::releaseEchoPad(int x,int y,bool activate) {
    echoPadHeld_=false;
    // A contact that outlasted the input window shouldn't restart the game.
    if(game_==ArcadeGame::Echo && activate && echo_.phase==echoPhaseAtPress_)echoTap(x,y);
}

void Arcade::presented() {
    dirty_=firstFrame_=false;
    // Even a touch that ended before the first frame gets a visible press.
    if(echoPressedPad_>=0 && !echoPressPresented_) {
        echoPressPresented_=true;
        echoPressTime_=0.09f;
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

void Arcade::hoopsStep(float dt) {
    auto &h=hoops_;
    dirty_=true;
    h.time+=dt;
    if(h.phase==Shot::Aim) {
        h.x+=h.direction*std::min(172.0f,122.0f+6*h.score)*dt;
        if(h.x>CX+HoopsTravel || h.x<CX-HoopsTravel) {
            h.x=std::clamp(h.x,float(CX-HoopsTravel),float(CX+HoopsTravel));
            h.direction=-h.direction;
        }
    } else if(h.phase==Shot::Air && h.time>=HoopsFlightTime) {
        h.phase=Shot::Result;
        h.time=0;
        if(h.result==ShotResult::Made) {
            ++h.score;
            sound_=arcadeSuccessClip;
        } else if(h.result==ShotResult::Long) {
            sound_=hoopsBonkClip;
        } else {
            sound_=arcadeMissClip;
            if(h.result==ShotResult::Airball && ++h.airballsSinceChant==HoopsAirballsPerChant) {
                h.airballsSinceChant=0;
                sound_=hoopsAirballClip;
            }
        }
    } else if(h.phase==Shot::Result && h.time>=HoopsResultTime) {
        // A timed break waits for the full chant before leaving Hoops.
        if(h.result==ShotResult::Airball && h.airballsSinceChant==0 &&
           h.time<outputSamples(clips[hoopsAirballClip])/float(OutputRate))return;
        h.phase=Shot::Aim;
        h.x=h.direction>0?CX-HoopsTravel:CX+HoopsTravel;
        h.player=nextPlayer();
    }
}

void Arcade::press(int64_t nowMs) {
    auto &h=hoops_;
    if(game_!=ArcadeGame::Hoops || (h.phase!=Shot::Aim && h.phase!=Shot::Charge))return;
    h.phase=Shot::Charge;
    h.chargeStartedAt=nowMs;
    dirty_=true;
}

int Arcade::hoopsChargeMs(int64_t nowMs) const {
    return int(std::clamp<int64_t>(nowMs-hoops_.chargeStartedAt,0,HoopsFullPowerMs));
}

Arcade::ShotResult Arcade::hoopsResult(int powerMs) const {
    if(powerMs<HoopsRimReachMs)return ShotResult::Airball;
    if(std::abs(hoops_.x-CX)>hoopsWindow(hoops_.score))return ShotResult::OffTarget;
    if(powerMs<HoopsMinPowerMs)return ShotResult::Short;
    if(powerMs>HoopsMaxPowerMs)return ShotResult::Long;
    return ShotResult::Made;
}

void Arcade::release(int64_t nowMs) {
    auto &h=hoops_;
    if(game_!=ArcadeGame::Hoops || h.phase!=Shot::Charge)return;
    h.releasedPowerMs=hoopsChargeMs(nowMs);
    h.result=hoopsResult(h.releasedPowerMs);
    h.phase=Shot::Air;
    h.time=0;
    sound_=hoopsShotClip;
    dirty_=true;
}

void Arcade::prepareFlight() {
    bird_.score=0;
    bird_.y=BirdStartY;
    bird_.speed=-190;
    bird_.time=0;
    bird_.scroll=0;
    bird_.flapTime=0;
    bird_.seedTime=0;
    bird_.turboTime=0;
    bird_.turboPipes=0;
    float x=257;
    int number=1;
    for(auto &gate:bird_.gates) {
        gate={x,188+int(random(63)),number++,false};
        x+=GateSpacing;
    }
    // Keep the RNG draw after the gates, even when the next sky is already set.
    constexpr int ThemeCount=sizeof FlightThemes/sizeof FlightThemes[0];
    const int rolledTheme=int(random(ThemeCount));
    const int theme=nextFlightTheme_<0?rolledTheme:nextFlightTheme_;
    bird_.theme=FlightThemes[theme];
    nextFlightTheme_=(theme+1)%ThemeCount;
    bird_.seedGate=3+int(random(3));
}

void Arcade::fly(float dt) {
    auto &b=bird_;
    if(b.phase==Flight::Ready)return;
    if(b.phase==Flight::Crashed) {
        if(b.time<CrashTime) {
            b.time=std::min(b.time+dt,CrashTime);
            dirty_=true;
        }
        return;
    }
    dirty_=true;
    b.flapTime=std::max(0.0f,b.flapTime-dt);
    b.seedTime+=dt;
    if(b.seedTime>=SeedBobPeriod)b.seedTime-=SeedBobPeriod;
    const bool turbo=b.turboPipes>0;
    const float speed=(104+std::min(72,b.score*5))*(turbo?2.1f:1.0f);
    b.scroll+=speed*dt;
    if(b.scroll>=8*SceneryRepeat)b.scroll-=8*SceneryRepeat;
    for(auto &gate:b.gates)gate.x-=speed*dt;
    for(auto &gate:b.gates) {
        if(gate.x+GateWidth+RimOverhang<=0) {
            float rightmost=gate.x;
            for(const auto &other:b.gates)rightmost=std::max(rightmost,other.x);
            gate={rightmost+GateSpacing,188+int(random(63)),
                  gate.number+int(sizeof b.gates/sizeof b.gates[0]),false};
        }
    }
    if(turbo) {
        b.turboTime+=dt;
        // Stay in the current gap until the bird is fully clear of the trailing rim.
        const Gate *next=nullptr;
        for(const auto &gate:b.gates)
            if(gate.x+GateWidth+RimOverhang>BirdX-BirdRadius && (!next||gate.x<next->x))
                next=&gate;
        const float delta=std::clamp(next->center-b.y,-TurboSteerSpeed*dt,TurboSteerSpeed*dt);
        b.speed=dt>0?delta/dt:0;
    } else {
        b.speed=std::min(b.speed+610*dt,310.0f);
    }
    b.y+=b.speed*dt;
    const int halfGap=std::max(57,72-b.score);
    bool hit=b.y-BirdRadius<=FlightCeiling || b.y+BirdRadius>=GroundY;
    for(const auto &gate:b.gates)
        if(BirdX+BirdRadius>gate.x-RimOverhang && BirdX-BirdRadius<gate.x+GateWidth+RimOverhang)
            hit|=b.y-BirdRadius<gate.center-halfGap || b.y+BirdRadius>gate.center+halfGap;
    if(hit) {
        b.phase=Flight::Crashed;
        b.time=0;
        b.turboPipes=0;
        b.y=std::clamp(b.y,float(FlightCeiling+BirdRadius),float(GroundY-BirdRadius));
        sound_=birdCrashClip;
        return;
    }
    for(auto &gate:b.gates) {
        // Score as the pipe's trailing rim crosses the bird's center.
        if(!gate.passed && gate.x+GateWidth+RimOverhang<=BirdX) {
            gate.passed=true;
            ++b.score;
            if(!turbo || --b.turboPipes==0) {
                if(turbo)b.speed=0;
                sound_=arcadeScoreClip;
            }
        }
        if(gate.number==b.seedGate) {
            const float dx=gate.x-SeedLead-BirdX;
            const float dy=flightSeedY(gate.center,b.seedTime)-b.y;
            if(dx*dx+dy*dy<=SeedPickupRadius*SeedPickupRadius) {
                b.turboPipes=TurboLength;
                b.turboTime=0;
                b.speed=0;
                b.seedGate+=TurboLength+5+int(random(4));
                sound_=birdTurboClip;
            } else if(dx<-SeedPickupRadius) {
                b.seedGate+=5+int(random(4));
            }
        }
    }
}

void Arcade::step(float dt,float xTilt,float yTilt) {
    if(game_==ArcadeGame::Horse) {
        // A slow panel update must not stretch the gallop or jump. Catch up
        // in collision-safe steps, bounding the work after a long interruption.
        dt=std::clamp(dt,0.f,.2f);
        while(dt>0) {
            const float slice=std::min(dt,.025f);
            horseStep(slice);
            dt-=slice;
        }
        return;
    }
    dt=std::clamp(dt,0.0f,0.05f);
    if(game_==ArcadeGame::Echo)echoStep(dt);
    else if(game_==ArcadeGame::Hoops)hoopsStep(dt);
    else if(game_==ArcadeGame::Flappy)fly(dt);
    else if(game_==ArcadeGame::GrandPrix && grandPrix_.moving()) {
        const auto clip=grandPrix_.step(dt,xTilt,yTilt);
        if(clip!=NoClip)sound_=clip;
        dirty_=true;
    }
}

void Arcade::tap(int x,int y) {
    if(game_==ArcadeGame::Echo)echoTap(x,y);
    else if(game_==ArcadeGame::Horse)horseTap();
    else if(game_==ArcadeGame::Flappy) {
        if(bird_.turboPipes>0)return;
        if(bird_.phase==Flight::Flying)bird_.speed=-216;
        else if(bird_.phase==Flight::Ready)bird_.phase=Flight::Flying;
        else if(bird_.time>=CrashTime) {
            prepareFlight();
            bird_.phase=Flight::Flying;
            firstFrame_=true; // Replace the crash treatment below the sky clip as well.
        } else return;
        bird_.flapTime=2*WingStrokeTime;
        sound_=birdFlapClip;
        dirty_=true;
    } else if(game_==ArcadeGame::GrandPrix) {
        const auto clip=grandPrix_.tap();
        if(clip!=NoClip)sound_=clip;
        dirty_=true;
    }
}

void Arcade::drawEcho(Gfx &g) const {
    const bool good=echo_.phase==EchoPhase::Good;
    const bool playingNote=echo_.phase==EchoPhase::Show && echo_.lit>=0;
    const int pressedPad=playingNote?echo_.lit:echoPressedPad_;
    drawArcadeArt(g,echoDialArt);
    if(echo_.lit>=0 && echo_.lit!=pressedPad)drawArcadeArt(g,echoLights[echo_.lit]);
    if(pressedPad>=0)drawArcadeArt(g,echoPressedArt[pressedPad]);
    if(good)drawArcadeArt(g,echoGoodArt);

    char round[6];
    std::snprintf(round,sizeof(round),"%u",unsigned(echo_.length));
    const bool ready=echo_.phase==EchoPhase::Ready;
    const int scale=ready?4:echo_.length<100?8:6;
    const auto signal=good?Gold:seaside::glass;
    pixelui::hud(g,CX-70,CX-34,140,68,signal);
    g.textCentered(CX,CX,ready?"ECHO":round,EchoText,scale,true);
    if(good) {
        pixelui::hud(g,CX-58,CX+32,116,24,signal);
        g.textCentered(CX,CX+44,"GOED ZO!",EchoFeedback,2,true);
    }
}

void Arcade::drawHoops(Gfx &g,int64_t nowMs) const {
    const auto &h=hoops_;
    const bool aiming=h.phase==Shot::Aim;
    const bool charging=h.phase==Shot::Charge;
    const bool result=h.phase==Shot::Result;
    const int window=hoopsWindow(h.score);
    const bool onTarget=aiming&&std::abs(h.x-CX)<=window;
    const bool made=result&&h.result==ShotResult::Made;
    const int side=h.x<CX?-1:1;
    const float flight=h.phase==Shot::Air?h.time/HoopsFlightTime:0;
    const int sway=made?int(10*std::sin(h.time*22)*std::max(0.0f,1-h.time*2.7f)):0;
    const int powerMs=charging?hoopsChargeMs(nowMs):h.releasedPowerMs;
    const bool wide=(charging||h.result==ShotResult::Airball)
        ?std::abs(h.x-CX)>window:h.result==ShotResult::OffTarget;
    const bool clipsRim=h.result==ShotResult::Short;
    const bool hitsBoard=h.result==ShotResult::Long;
    float targetX=wide?CX+side*96:CX;
    float targetY=HoopsRimY;
    // Shot outcomes change at fixed thresholds; the guide and flight share a continuous path.
    constexpr float MadeArc=140.0f+370.0f*HoopsMinPowerMs/HoopsFullPowerMs;
    const float arc=powerMs<HoopsMinPowerMs
        ?36.0f+(MadeArc-36.0f)*powerMs/HoopsMinPowerMs
        :140.0f+370.0f*powerMs/HoopsFullPowerMs;
    if(powerMs<HoopsMinPowerMs) {
        constexpr int LipY=HoopsRimY+4+HoopsBallRadius;
        const float lipX=wide?targetX:CX+side*20;
        if(powerMs<HoopsRimReachMs) {
            const float reach=float(powerMs)/HoopsRimReachMs;
            targetX=h.x+(lipX-h.x)*reach;
            targetY=HoopsLaunchY+(LipY-HoopsLaunchY)*reach;
        } else {
            const float approach=float(powerMs-HoopsRimReachMs)/(HoopsMinPowerMs-HoopsRimReachMs);
            targetX=lipX+(targetX-lipX)*approach;
            targetY=LipY+(HoopsRimY-LipY)*approach;
        }
    } else if(powerMs>HoopsMaxPowerMs) {
        const float excess=float(powerMs-HoopsMaxPowerMs)/(HoopsFullPowerMs-HoopsMaxPowerMs);
        targetY-=51*excess; // Rise into the backboard's glass as power increases.
        if(!wide)targetX+=side*24*excess;
    }
    auto shotX=[&](float t){return int(h.x+(targetX-h.x)*t);};
    auto shotY=[&](float t){return int(HoopsLaunchY+(targetY-HoopsLaunchY)*t-arc*t*(1-t));};
    int ballX=int(h.x), ballY=HoopsLaunchY;
    if(h.phase==Shot::Air) {
        ballX=shotX(flight);
        ballY=shotY(flight);
    } else if(result) {
        constexpr float FloorTime=0.53f;
        constexpr float BounceVelocity=150, BounceGravity=540;
        const float motionTime=std::min(h.time,FloorTime+BounceVelocity/BounceGravity);
        const float fall=std::min(1.0f,motionTime/FloorTime);
        const float bounce=std::max(0.0f,motionTime-FloorTime);
        const float drift=hitsBoard?73+0.15f*(powerMs-HoopsMaxPowerMs):clipsRim?65:30;
        ballX=int(targetX+motionTime*(made?22:side*drift));
        constexpr int BounceY=HoopsFeetY-HoopsBallRadius;
        const float drop=hitsBoard?fall*fall:fall*(0.75f+0.25f*fall);
        const float rebound=hitsBoard?-85*fall*(1-fall):0;
        ballY=int(targetY+(BounceY-targetY)*drop+rebound+bounce*(BounceGravity*bounce-BounceVelocity));
    }

    // Keep the static perimeter and header out of the dirty bands during play.
    if(!firstFrame_)g.setClip(92,43,282,396);
    drawArcadeArt(g,hoopsCourtArt);
    pixelui::hud(g,CX-76,15,152,26,Gold);
    g.textCentered(CX,28,"H O O P S",HoopsLight,2,true);
    char points[12];
    std::snprintf(points,sizeof(points),"%d",h.score);
    const int scoreScale=h.score<10000?6:4;
    const int scoreWidth=std::max(108,Gfx::textWidth(points,scoreScale,true)+24);
    pixelui::hud(g,CX-scoreWidth/2,43,scoreWidth,56,made?HoopsMint:Gold);
    g.textCentered(CX,71,points,made?HoopsMint:HoopsLight,scoreScale,true);

    hoopsNet(g,sway);
    if(charging) {
        for(int i=1;i<=12;++i) {
            const float t=i/12.0f;
            g.fillRect(shotX(t)-1,shotY(t)-1,3,3,Gold);
        }
    }
    constexpr int TrackY=HoopsFeetY+11;
    constexpr int Left=CX-HoopsTravel, Width=2*HoopsTravel+1;
    if(aiming||charging)
        pixelui::chamfer(g,Left-6,TrackY-9,Width+12,18,4,HoopsNight);
    if(aiming) {
        g.fillRect(Left,TrackY-1,Width,2,seaside::muted);
        g.fillRect(CX-window,TrackY-2,2*window+1,4,onTarget?HoopsMint:rgb(101,164,132));
        const int halfHeight=onTarget?7:4;
        g.fillRect(int(h.x)-2,TrackY-halfHeight,5,2*halfHeight+1,HoopsLight);
    } else if(charging) {
        constexpr int SweetStart=Left+Width*HoopsMinPowerMs/HoopsFullPowerMs;
        constexpr int SweetEnd=Left+Width*HoopsMaxPowerMs/HoopsFullPowerMs;
        const auto fill=powerMs>HoopsMaxPowerMs?seaside::coral:Gold;
        g.fillRect(Left,TrackY-2,Width,6,seaside::muted);
        g.fillRect(Left,TrackY-2,Width*powerMs/HoopsFullPowerMs,6,fill);
        g.fillRect(SweetStart,TrackY-5,SweetEnd-SweetStart+1,2,HoopsMint);
        g.fillRect(SweetStart,TrackY+4,SweetEnd-SweetStart+1,2,HoopsMint);
    }
    const int reach=h.phase==Shot::Air?int(24*std::sin(flight*3.141593f)):0;
    hoopsPlayer(g,int(h.x),reach,h.player);
    hoopsBall(g,ballX,ballY);
    // On a make, the ball passes behind the front rim and the net cords.
    if(made&&ballY<235)hoopsNet(g,sway);

    const char *label=nullptr;
    auto labelColor=HoopsLight;
    if(aiming)label="TIK EN HOUD VAST";
    else if(charging) {
        if(powerMs<HoopsMinPowerMs)label="HOUD VAST";
        else if(powerMs<=HoopsMaxPowerMs) { label="LAAT LOS!"; labelColor=HoopsMint; }
        else label="TE HARD";
    } else if(result) {
        switch(h.result) {
            case ShotResult::Made: label="RAAK!"; labelColor=HoopsMint; break;
            case ShotResult::OffTarget: label="NAAST!"; break;
            case ShotResult::Short: label="TE ZACHT"; break;
            case ShotResult::Long: label="TE HARD"; break;
            case ShotResult::Airball: label="AIRBALL!"; break;
        }
    }
    if(label) {
        const int scale=result?3:2;
        const int width=Gfx::textWidth(label,scale,true)+28;
        pixelui::hud(g,CX-width/2,410,width,28,made?HoopsMint:Gold);
        g.textCentered(CX,424,label,labelColor,scale,true);
    }
    g.clearClip();
}

void Arcade::drawFlight(Gfx &g) const {
    const auto &b=bird_;
    const bool crashed=b.phase==Flight::Crashed;
    if(firstFrame_||crashed)flightGround(g,b.theme);
    g.setClip(0,0,Gfx::W,GroundY);
    flightLandscape(g,b.theme,int(b.scroll));
    const auto &pipes=b.theme==FlightTheme::Sunset?SunsetPipes:
                      b.theme==FlightTheme::Night?NightPipes:DayPipes;
    const int halfGap=std::max(57,72-b.score);
    for(const auto &gate:b.gates) {
        const int x=int(gate.x);
        if(x-RimOverhang<Gfx::W)
            flightPipe(g,x,gate.center-halfGap,gate.center+halfGap,pipes);
        if(b.phase==Flight::Flying && gate.number==b.seedGate && x-SeedLead<Gfx::W+16)
            flightSeed(g,x-SeedLead,flightSeedY(gate.center,b.seedTime),b.seedTime);
    }
    const float fall=crashed?b.time/CrashTime:0;
    const int birdX=BirdX-int(28*fall*(2-fall));
    const int birdY=int(b.y+(GroundY-BirdRadius-b.y)*fall*fall);
    auto wing=BirdWing::Level;
    if(b.turboPipes>0) {
        flightTurboTrail(g,birdX,birdY,b.turboTime,b.speed);
        wing=int(b.turboTime*22)%2?BirdWing::Up:BirdWing::Down;
    } else if(b.phase==Flight::Flying && b.flapTime>0)
        wing=b.flapTime>WingStrokeTime?BirdWing::Down:BirdWing::Up;
    bird(g,birdX,birdY,3,wing);
    if(b.phase==Flight::Ready) {
        pixelui::hud(g,BirdX-110,260,220,30,seaside::glass);
        g.textCentered(BirdX,275,"TIK OM TE VLIEGEN",Cream,2,false);
    }
    g.clearClip();
    if(crashed)flightCrash(g,fall);
    flightScore(g,b.score);
    if(b.turboPipes>0)flightTurboHud(g,b.turboPipes);
}

void Arcade::draw(Gfx &g,int64_t nowMs) const {
    if(game_==ArcadeGame::Horse) {
        drawHorse(g);
        return;
    }
    if(game_==ArcadeGame::GrandPrix) {
        grandPrix_.draw(g);
        return;
    }
    if(game_==ArcadeGame::Flappy) {
        drawFlight(g);
        return;
    }
    if(game_==ArcadeGame::Echo) {
        drawEcho(g);
        return;
    }
    if(game_==ArcadeGame::Hoops) {
        drawHoops(g,nowMs);
        return;
    }
    g.clear(Ink);
}

void Arcade::drawPicker(Gfx &g,std::optional<ArcadeGame> pressed) {
    Ui ui(g);
    ui.menuBackground();
    ui.label(Playground,CX,55,Ink);
    int i=0;
    for(const auto &tile:PickerGames) {
        const bool active=pressed==tile.game;
        const int x=pickerX(i), y=pickerY(i)+(active?3:0);
        if(!active)ui.rounded(x,y+3,PickerWidth,PickerHeight,21,seaside::seam);
        ui.rounded(x,y,PickerWidth,PickerHeight,21,active?seaside::glass:Cream);
        ui.image(pickerPreviews[tile.label-Marbles],x,y-12,Ink);
        ui.label(tile.label,x,y+32,Ink);
        ++i;
    }
}

bool Arcade::pick(int x,int y,ArcadeGame &game) {
    int i=0;
    for(const auto &tile:PickerGames) {
        if(inside(x,y,pickerX(i)-PickerWidth/2,pickerY(i)-PickerHeight/2,PickerWidth,PickerHeight)) {
            game=tile.game;
            return true;
        }
        ++i;
    }
    return false;
}

ArcadeGame Arcade::nextBreakGame() {
    const auto game = PickerGames[breakIndex_].game;
    breakIndex_ = (breakIndex_ + 1) % (sizeof PickerGames / sizeof PickerGames[0]);
    return game;
}

}
