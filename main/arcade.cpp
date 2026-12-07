// Echo and Hoops adapt the games in PartiallyFrozen/tilt-a-tron (LICENSE.upstream).
// Flappy Bird uses newly drawn artwork and a short, forgiving course for the watch.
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
constexpr int HoopsTravel=87, HoopsRimY=174;
constexpr int HoopsFeetY=388, HoopsLaunchY=HoopsFeetY-91;
constexpr float HoopsFlightTime=0.58f;
constexpr int HoopsMinPowerMs=520, HoopsMaxPowerMs=780, HoopsFullPowerMs=1150;
constexpr auto HoopsNight=rgb(33,22,43), HoopsLight=rgb(255,230,191);
constexpr auto HoopsMint=rgb(152,245,191);
// The shooter is drawn at random for each attempt.
struct HoopsLook { wc::Color skin, hair; const char *number; };
constexpr HoopsLook HoopsRoster[]={
    {rgb(112,70,48),rgb(26,20,24),"7"},
    {rgb(238,186,132),rgb(24,22,32),"10"},
    {rgb(255,219,186),rgb(148,98,62),"23"},
};
constexpr int HoopsRosterSize=sizeof HoopsRoster/sizeof HoopsRoster[0];
int hoopsWindow(int score) { return std::max(25,32-score); }
constexpr int BirdX=134, BirdStartY=230, BirdRadius=13;
// At BirdX the round panel begins below the top of the framebuffer.
constexpr int FlightCeiling=24, GroundY=380;
constexpr int GateWidth=62, GateSpacing=152, RimOverhang=3, RimHeight=21;
constexpr float CrashTime=0.35f;
constexpr auto FlightInk=rgb(49,44,35);
constexpr FlightTheme FlightThemes[]={FlightTheme::Day,FlightTheme::Sunset,FlightTheme::Night};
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
    {ArcadeGame::Maze,"KNIKKERS"}, {ArcadeGame::Echo,"ECHO"}, {ArcadeGame::Hoops,"HOOPS"},
    {ArcadeGame::Flappy,"FLAPPY BIRD"}, {ArcadeGame::GrandPrix,"GRAND PRIX"},
    {ArcadeGame::Penalty,"PENALTY"},
};
constexpr int PickerTop=92, PickerWidth=294, PickerHeight=50, PickerStride=60;

int pickerWidth(ArcadeGame game) {
    // The bottom row is closer to the edge of the circular display.
    return game==ArcadeGame::Penalty?214:PickerWidth;
}

bool inside(int x,int y,int left,int top,int width,int height) {
    return x>=left&&x<left+width&&y>=top&&y<top+height;
}

void pill(Gfx &g,int x,int y,int w,int h,wc::Color color) {
    g.fillCircle(x+h/2,y+h/2,h/2,color);
    g.fillCircle(x+w-h/2,y+h/2,h/2,color);
    g.fillRect(x+h/2,y,w-h,h,color);
}

void bird(Gfx &g,int x,int y,int scale=3) {
    constexpr char sprite[][18]={
        ".....######......",
        "...##RRRRWW##....",
        "..#RRRRR#WWWW#...",
        ".#RRRRRR#WW#W#...",
        ".###RRRR#WW#W#...",
        "#LLL#RRRR#WW#....",
        "#LLLL#RRR#######.",
        ".#LL#RRR#YYYYYYY#",
        "..##RRRR#YY######",
        "...#OOORR#YYYYY#.",
        "....##OOOO#####..",
        "......####.......",
    };
    constexpr char shades[]=".#RWLOY";
    constexpr wc::Color colors[]={0,FlightInk,rgb(246,102,47),rgb(255,255,247),
                                  rgb(250,237,192),rgb(187,66,34),rgb(255,199,66)};
    for(int row=0;row<12;++row) {
        int col=0;
        while(col<17) {
            const int start=col;
            const char pixel=sprite[row][col++];
            while(col<17&&sprite[row][col]==pixel)++col;
            if(pixel=='.')continue;
            const char *shade=std::find(shades,shades+sizeof(shades)-1,pixel);
            g.fillRect(x+(start-8)*scale,y+(row-6)*scale,(col-start)*scale,scale,colors[shade-shades]);
        }
    }
}

wc::Color mix(wc::Color under,wc::Color over,unsigned coverage);

struct SkyStop { int y; wc::Color color; };
constexpr SkyStop SunsetSky[]={
    {0,rgb(52,30,84)}, {92,rgb(96,43,102)}, {184,rgb(184,74,108)},
    {268,rgb(242,132,95)}, {GroundY,rgb(255,204,125)},
};
constexpr int SunsetSkyCount=sizeof SunsetSky/sizeof SunsetSky[0];
constexpr SkyStop NightSky[]={
    {0,rgb(5,8,24)}, {120,rgb(9,15,38)},
    {250,rgb(16,28,54)}, {GroundY,rgb(30,52,80)},
};
constexpr int NightSkyCount=sizeof NightSky/sizeof NightSky[0];

wc::Color skyAt(const SkyStop *stops,int count,int y) {
    int i=0;
    while(i<count-2&&y>=stops[i+1].y)++i;
    const int span=stops[i+1].y-stops[i].y;
    const int offset=std::clamp(y-stops[i].y,0,span);
    return mix(stops[i].color,stops[i+1].color,unsigned(span?offset*255/span:255));
}

void skyGradient(Gfx &g,const SkyStop *stops,int count) {
    for(int y=0;y<GroundY;++y)g.fillRect(0,y,Gfx::W,1,skyAt(stops,count,y));
}

void sunsetSun(Gfx &g) {
    constexpr int SunX=352, SunY=258;
    const auto sky=skyAt(SunsetSky,SunsetSkyCount,SunY);
    g.fillCircle(SunX,SunY,66,mix(sky,rgb(255,174,110),48));
    g.fillCircle(SunX,SunY,53,mix(sky,rgb(255,196,124),116));
    g.fillCircle(SunX,SunY,41,rgb(255,228,154));
}

void sunsetCloud(Gfx &g,int x,int y,int w) {
    constexpr auto Body=rgb(112,57,94), Under=rgb(255,158,116);
    pill(g,x,y+6,w-10,9,Under);
    pill(g,x+6,y,w-16,14,Body);
    g.fillCircle(x+w/3,y,10,Body);
    g.fillCircle(x+w*2/3,y-4,13,Body);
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
    constexpr auto Dim=rgb(150,172,206), Bright=rgb(240,247,255);
    for(const auto &star:stars) {
        if(star.bright) {
            g.vline(star.x,star.y-2,5,Bright);
            g.hline(star.x-2,star.y,5,Bright);
        } else g.fillRect(star.x,star.y,2,2,Dim);
    }
}

void nightMoon(Gfx &g) {
    constexpr int MoonX=350, MoonY=112;
    const auto sky=skyAt(NightSky,NightSkyCount,MoonY);
    g.fillCircle(MoonX,MoonY,58,mix(sky,rgb(196,214,236),40));
    g.fillCircle(MoonX,MoonY,45,mix(sky,rgb(225,232,236),84));
    g.fillCircle(MoonX,MoonY,34,rgb(246,240,214));
    g.fillCircle(MoonX-9,MoonY-9,7,rgb(219,211,184));
    g.fillCircle(MoonX+8,MoonY+8,9,rgb(224,216,188));
    g.fillCircle(MoonX-5,MoonY+14,4,rgb(232,224,196));
}

void nightCloud(Gfx &g,int x,int y,int w) {
    constexpr auto Body=rgb(25,37,64), Rim=rgb(56,76,110);
    pill(g,x,y,w,7,Body);
    pill(g,x+18,y-5,w-42,8,Body);
    g.hline(x+10,y+7,w-24,Rim);
}

struct SkylineStyle { wc::Color body, roof, window, darkWindow; int litEvery; };

void flightSkyline(Gfx &g,const SkylineStyle &style) {
    constexpr int Roofs[]={343,350,326,337,347,328,339};
    for(int i=0,x=0;x<Gfx::W;++i,x+=29) {
        const int roof=Roofs[i%7];
        g.fillRect(x,roof+4,23,GroundY-roof-4,style.body);
        g.fillRect(x+4,roof,15,4,style.roof);
        int row=0;
        for(int y=roof+9;y<GroundY-12;y+=9,++row) {
            const bool lit=style.litEvery==0||(i+row)%style.litEvery==0;
            const auto window=lit?style.window:style.darkWindow;
            g.fillRect(x+5,y,4,5,window);
            g.fillRect(x+14,y,4,5,window);
        }
    }
}

void flightBushes(Gfx &g,wc::Color body,wc::Color crown) {
    for(int x=-8;x<Gfx::W;x+=46) {
        const int top=348+(x+8)%5*3;
        g.fillRect(x,top+9,46,GroundY-top-9,body);
        g.fillRect(x+4,top+4,38,5,body);
        g.fillRect(x+11,top,23,4,crown);
    }
}

void flightDayLandscape(Gfx &g) {
    g.clear(rgb(79,180,195));
    constexpr auto Cloud=rgb(227,247,210), Skyline=rgb(165,219,191);
    constexpr auto Windows=rgb(198,235,201), Bush=rgb(132,216,115);
    g.fillRect(0,320,Gfx::W,GroundY-320,Cloud);
    constexpr int CloudTops[]={293,304,298,288,297,303,291,299};
    for(int i=0,x=-8;x<Gfx::W;++i,x+=62) {
        const int top=CloudTops[i%8];
        g.fillRect(x,top+14,60,320-top-14,Cloud);
        g.fillRect(x+5,top+8,50,12,Cloud);
        g.fillRect(x+13,top+3,34,10,Cloud);
        g.fillRect(x+22,top,17,5,Cloud);
    }
    flightSkyline(g,{Skyline,Skyline,Windows,Windows,0});
    flightBushes(g,Bush,Bush);
}

void flightSunsetLandscape(Gfx &g) {
    skyGradient(g,SunsetSky,SunsetSkyCount);
    sunsetSun(g);
    sunsetCloud(g,18,122,132);
    sunsetCloud(g,250,108,150);
    sunsetCloud(g,58,196,104);
    sunsetCloud(g,316,176,116);
    flightSkyline(g,{rgb(64,33,68),rgb(64,33,68),rgb(255,188,108),rgb(96,52,88),0});
    flightBushes(g,rgb(78,40,70),rgb(108,56,88));
}

void flightNightLandscape(Gfx &g) {
    skyGradient(g,NightSky,NightSkyCount);
    nightStars(g);
    nightMoon(g);
    nightCloud(g,34,152,118);
    nightCloud(g,238,226,142);
    nightCloud(g,62,262,92);
    flightSkyline(g,{rgb(10,16,32),rgb(10,16,32),rgb(255,206,122),rgb(20,29,46),3});
    flightBushes(g,rgb(9,26,30),rgb(24,48,50));
}

void flightLandscape(Gfx &g,FlightTheme theme) {
    if(theme==FlightTheme::Sunset)flightSunsetLandscape(g);
    else if(theme==FlightTheme::Night)flightNightLandscape(g);
    else flightDayLandscape(g);
}

struct GroundStyle {
    wc::Color base, edge, lip, grass, stripe, low, foot;
};
constexpr GroundStyle DayGround={
    rgb(222,212,141),FlightInk,rgb(224,243,142),rgb(174,217,92),
    rgb(125,189,69),rgb(99,145,59),rgb(199,180,106),
};
constexpr GroundStyle SunsetGround={
    rgb(96,56,74),rgb(38,24,44),rgb(255,176,120),rgb(150,78,92),
    rgb(112,54,76),rgb(72,42,62),rgb(120,72,84),
};
constexpr GroundStyle NightGround={
    rgb(28,42,50),rgb(6,10,20),rgb(92,134,126),rgb(20,44,42),
    rgb(12,32,32),rgb(8,20,24),rgb(36,54,56),
};

void flightGround(Gfx &g,FlightTheme theme) {
    const auto &style=theme==FlightTheme::Sunset?SunsetGround:
                      theme==FlightTheme::Night?NightGround:DayGround;
    g.fillRect(0,GroundY,Gfx::W,Gfx::H-GroundY,style.base);
    g.fillRect(0,GroundY,Gfx::W,3,style.edge);
    g.fillRect(0,GroundY+3,Gfx::W,3,style.lip);
    g.fillRect(0,GroundY+6,Gfx::W,15,style.grass);
    for(int x=-16;x<Gfx::W;x+=26)
        for(int step=0;step<5;++step)
            g.fillRect(x-step*3,GroundY+6+step*3,12,3,style.stripe);
    g.fillRect(0,GroundY+21,Gfx::W,3,style.low);
    g.fillRect(0,GroundY+24,Gfx::W,4,style.foot);
}

struct PipeColors { wc::Color ink, band[10]; };
constexpr PipeColors DayPipes={
    FlightInk,
    {rgb(102,143,58),rgb(135,173,68),rgb(163,197,79),rgb(195,225,101),
     rgb(219,242,121),rgb(199,226,103),rgb(158,191,75),rgb(118,153,57),
     rgb(86,119,46),rgb(63,86,37)},
};
constexpr PipeColors SunsetPipes={
    rgb(48,24,34),
    {rgb(78,38,40),rgb(108,50,40),rgb(138,62,42),rgb(174,80,46),
     rgb(206,102,54),rgb(232,124,62),rgb(246,146,72),rgb(210,110,54),
     rgb(164,78,46),rgb(112,48,38)},
};
constexpr PipeColors NightPipes={
    rgb(4,10,18),
    {rgb(10,34,34),rgb(16,48,44),rgb(22,64,56),rgb(30,84,70),
     rgb(40,106,86),rgb(54,130,104),rgb(44,112,92),rgb(32,88,76),
     rgb(22,64,58),rgb(14,42,40)},
};

void pipeSection(Gfx &g,int x,int y,int width,int height,const PipeColors &colors) {
    // Narrow color bands give the pipe the rounded, backlit edge of the reference.
    g.fillRect(x,y,width,height,colors.ink);
    for(int i=0;i<10;++i) {
        const int left=3+i*(width-6)/10,right=3+(i+1)*(width-6)/10;
        g.fillRect(x+left,y+3,right-left,height-6,colors.band[i]);
    }
}

void flightPipe(Gfx &g,int x,int upper,int lower,const PipeColors &colors) {
    pipeSection(g,x,-3,GateWidth,upper-RimHeight+6,colors);
    pipeSection(g,x,lower+RimHeight-3,GateWidth,GroundY-lower-RimHeight+6,colors);
    pipeSection(g,x-RimOverhang,upper-RimHeight,GateWidth+2*RimOverhang,RimHeight,colors);
    pipeSection(g,x-RimOverhang,lower,GateWidth+2*RimOverhang,RimHeight,colors);
}

void flightScore(Gfx &g,int score,FlightTheme theme) {
    constexpr uint16_t Digits[]={
        0b111'101'101'101'111, 0b010'110'010'010'111,
        0b111'001'111'100'111, 0b111'001'111'001'111,
        0b101'101'111'001'001, 0b111'100'111'001'111,
        0b111'100'111'101'111, 0b111'001'001'001'001,
        0b111'101'111'101'111, 0b111'101'111'001'111,
    };
    char points[12];
    const int count=std::snprintf(points,sizeof(points),"%d",score);
    constexpr int DigitWidth=24, Advance=34, Top=63;
    const int left=CX-((count-1)*Advance+DigitWidth)/2;
    const auto ink=theme==FlightTheme::Sunset?rgb(58,28,52):
                   theme==FlightTheme::Night?rgb(8,13,26):FlightInk;
    const auto face=theme==FlightTheme::Sunset?rgb(255,236,198):
                    theme==FlightTheme::Night?rgb(255,232,176):rgb(255,255,247);
    for(int edge:{3,0}) {
        const auto color=edge?ink:face;
        for(int i=0;i<count;++i) {
            const auto digit=Digits[points[i]-'0'];
            for(int row=0;row<5;++row)
                for(int col=0;col<3;++col)
                    if(digit&(1u<<(14-row*3-col)))
                        g.fillRect(left+i*Advance+col*8-edge,Top+row*7-edge,
                                   8+2*edge,7+2*edge,color);
        }
    }
}

void flightCrash(Gfx &g,float progress) {
    constexpr auto CrashInk=rgb(20,25,32), Coral=rgb(255,136,100);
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

    g.fillRect(CX-106,181,212,90,CrashInk);
    g.textCentered(CX,211,"BOTS!",Coral,5,true);
    if(progress>=1)g.textCentered(CX,247,"TIK OPNIEUW",Cream,2,true);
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

void hoopsCourt(Gfx &g) {
    constexpr int Floor=222, FreeThrow=330, LaneRadius=112;
    constexpr auto Wall=rgb(63,37,59), Wood=rgb(173,104,66);
    constexpr auto Paint=rgb(46,102,92), Line=rgb(232,188,144);
    g.fillRect(0,Floor,Gfx::W,Gfx::H-Floor,Wood);
    // Frame the key and its free-throw arc; the rest of the court lies off-screen.
    g.fillCircle(CX,FreeThrow,LaneRadius,Line);
    g.fillCircle(CX,FreeThrow,LaneRadius-3,Paint);
    g.fillRect(CX-LaneRadius,Floor+3,2*LaneRadius+1,FreeThrow-Floor-2,Line);
    g.fillRect(CX-LaneRadius+3,Floor+3,2*LaneRadius-5,FreeThrow-Floor-2,Paint);
    g.fillRect(CX-LaneRadius,FreeThrow,2*LaneRadius+1,3,Line);
    g.fillRect(0,0,Gfx::W,Floor,Wall);
    g.fillRect(0,Floor,Gfx::W,3,Line);
}

void hoopsBackboard(Gfx &g) {
    // The backboard uses the familiar 72:42 basketball proportions.
    g.fillRect(CX-72,96,144,84,HoopsLight);
    g.fillRect(CX-68,100,136,76,rgb(120,100,130));
    g.rect(CX-25,131,50,43,HoopsLight);
    g.rect(CX-24,132,48,42,HoopsLight);
}

void hoopsNet(Gfx &g,int sway) {
    constexpr int Top=HoopsRimY+3, Bottom=214;
    constexpr auto Cord=rgb(229,203,185);
    for(int x=-30;x<=30;x+=12) {
        g.line(CX+x,Top,CX+x*2/3+sway,Bottom,Cord);
        if(x<30) {
            g.line(CX+x,Top,CX+(x+12)*2/3+sway,Bottom,Cord);
            g.line(CX+x+12,Top,CX+x*2/3+sway,Bottom,Cord);
        }
    }
    g.hline(CX-20+sway,Bottom,41,Cord);
    pill(g,CX-35,HoopsRimY-3,70,7,rgb(238,110,66));
}

void hoopsPlayer(Gfx &g,int x,int reach,int look) {
    const auto &player=HoopsRoster[look%HoopsRosterSize];
    const auto Skin=player.skin;
    constexpr auto Jersey=rgb(35,51,78), Trim=rgb(115,175,180);
    constexpr int Feet=HoopsFeetY, ElbowY=Feet-53;
    const int handY=HoopsLaunchY+9-reach;
    for(int side:{-1,1}) {
        const int leg=x+side*11;
        g.fillRect(leg-5,Feet-26,10,19,Skin);
        g.fillRect(leg-5,Feet-14,10,8,rgb(188,203,196));
        pill(g,leg-9,Feet-9,19,10,HoopsNight);
        g.hline(leg-8,Feet-1,17,HoopsLight);
        const int elbow=x+side*24, hand=x+side*(14-reach/5);
        g.fillCircle(elbow,ElbowY,6,Skin);
        for(int stroke=-4;stroke<=4;++stroke)
            g.line(elbow+stroke,ElbowY,hand+stroke,handY,Skin);
        g.fillCircle(hand,handY,5,Skin);
    }
    pill(g,x-20,Feet-58,40,22,Trim);
    pill(g,x-17,Feet-56,34,21,Jersey);
    g.fillRect(x-16,Feet-45,32,14,Jersey);
    g.fillRect(x-17,Feet-31,34,4,Trim);
    g.fillRect(x-17,Feet-27,14,9,HoopsNight);
    g.fillRect(x+3,Feet-27,14,9,HoopsNight);
    g.textCentered(x,Feet-40,player.number,HoopsLight,2,true);
    g.fillRect(x-6,Feet-63,12,10,Skin);
    g.fillCircle(x,Feet-70,12,Skin);
    g.fillCircle(x,Feet-74,12,player.hair);
}

void hoopsBall(Gfx &g,int x,int y) {
    constexpr int Radius=15;
    constexpr auto Leather=rgb(184,103,54), Seam=rgb(80,40,30);
    auto *pixels=g.pixels();
    for(int dy=-Radius;dy<=Radius;++dy) {
        for(int dx=-Radius;dx<=Radius;++dx) {
            const int d2=4*(square(dx)+square(dy));
            const unsigned edge=discCoverage(d2,Radius);
            if(!edge)continue;
            const bool channel=std::abs(dy+dx/3)<=1 || std::abs(dx-dy/2)<=1 ||
                               std::abs(std::abs(dx-dy/4)-9-dy*dy/24)<=1;
            const auto color=channel?Seam:Leather;
            auto &pixel=pixels[(y+dy)*Gfx::W+x+dx];
            pixel=mix(pixel,mix(Seam,color,discCoverage(d2,Radius-2)),edge);
        }
    }
    g.markDirty(x-Radius,y-Radius,2*Radius+1,2*Radius+1);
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
    hoops_={Shot::Aim,0,float(CX-HoopsTravel),0,1,0,ShotResult::OffTarget,0};
    if(game_==ArcadeGame::Hoops)hoops_.player=randomPlayer();
    bird_={};
    if(game_==ArcadeGame::Flappy)prepareFlight();
    if(game_==ArcadeGame::GrandPrix)grandPrix_.start(seed);
    if(game_==ArcadeGame::Penalty)penalty_.start();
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
    case ArcadeGame::Penalty: return penaltyMusicClip;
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
    case ArcadeGame::Penalty: return penalty_.roundInProgress();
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
        } else {
            sound_=arcadeMissClip;
        }
    } else if(h.phase==Shot::Result && h.time>=0.8f) {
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

void Arcade::release(int64_t nowMs) {
    auto &h=hoops_;
    if(game_!=ArcadeGame::Hoops || h.phase!=Shot::Charge)return;
    const auto heldMs=nowMs-h.chargeStartedAt;
    if(std::abs(h.x-CX)>hoopsWindow(h.score))h.result=ShotResult::OffTarget;
    else if(heldMs<HoopsMinPowerMs)h.result=ShotResult::Short;
    else if(heldMs>HoopsMaxPowerMs)h.result=ShotResult::Long;
    else h.result=ShotResult::Made;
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
    float x=257;
    for(auto &gate:bird_.gates) {
        gate={x,188+int(random(63)),false};
        x+=GateSpacing;
    }
    // Pick the sky after the gates so a seeded course keeps its layout.
    bird_.theme=FlightThemes[random(3)];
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
    b.speed=std::min(b.speed+610*dt,310.0f);
    b.y+=b.speed*dt;
    const float speed=104+std::min(72,b.score*5);
    const int halfGap=std::max(57,72-b.score);
    bool hit=b.y-BirdRadius<=FlightCeiling || b.y+BirdRadius>=GroundY;
    for(auto &gate:b.gates)gate.x-=speed*dt;
    for(auto &gate:b.gates) {
        if(gate.x+GateWidth+RimOverhang<=0) {
            float rightmost=gate.x;
            for(const auto &other:b.gates)rightmost=std::max(rightmost,other.x);
            gate={rightmost+GateSpacing,188+int(random(63)),false};
        }
        if(BirdX+BirdRadius>gate.x-RimOverhang && BirdX-BirdRadius<gate.x+GateWidth+RimOverhang)
            hit|=b.y-BirdRadius<gate.center-halfGap || b.y+BirdRadius>gate.center+halfGap;
        if(!hit && !gate.passed && gate.x+GateWidth+RimOverhang<BirdX-BirdRadius) {
            gate.passed=true;
            ++b.score;
            sound_=arcadeScoreClip;
        }
    }
    if(hit) {
        b.phase=Flight::Crashed;
        b.time=0;
        b.y=std::clamp(b.y,float(FlightCeiling+BirdRadius),float(GroundY-BirdRadius));
        sound_=birdCrashClip;
    }
}

void Arcade::step(float dt,float xTilt,float yTilt,float zTilt) {
    dt=std::clamp(dt,0.0f,0.05f);
    if(game_==ArcadeGame::Echo)echoStep(dt);
    else if(game_==ArcadeGame::Hoops)hoopsStep(dt);
    else if(game_==ArcadeGame::Flappy)fly(dt);
    else if(game_==ArcadeGame::GrandPrix && grandPrix_.moving()) {
        const auto clip=grandPrix_.step(dt,xTilt,yTilt);
        if(clip!=NoClip)sound_=clip;
        dirty_=true;
    } else if(game_==ArcadeGame::Penalty) {
        const auto clip=penalty_.step(dt,xTilt,yTilt,zTilt);
        if(clip!=NoClip)sound_=clip;
        dirty_=true;
    }
}

void Arcade::tap(int x,int y) {
    if(game_==ArcadeGame::Echo)echoTap(x,y);
    else if(game_==ArcadeGame::Flappy) {
        if(bird_.phase==Flight::Flying)bird_.speed=-216;
        else if(bird_.phase==Flight::Ready)bird_.phase=Flight::Flying;
        else if(bird_.time>=CrashTime) {
            prepareFlight();
            bird_.phase=Flight::Flying;
            firstFrame_=true; // Replace the crash treatment below the sky clip as well.
        } else return;
        sound_=birdFlapClip;
        dirty_=true;
    } else if(game_==ArcadeGame::GrandPrix) {
        const auto clip=grandPrix_.tap();
        if(clip!=NoClip)sound_=clip;
        dirty_=true;
    } else if(game_==ArcadeGame::Penalty) {
        const auto clip=penalty_.tap();
        if(clip!=NoClip)sound_=clip;
        dirty_=true;
    }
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
    int targetX=CX, targetY=HoopsRimY;
    switch(h.result) {
        case ShotResult::Made: break;
        case ShotResult::OffTarget: targetX+=side*57; break;
        case ShotResult::Short: targetX+=side*15; targetY+=58; break;
        case ShotResult::Long: targetX+=side*43; targetY-=54; break;
    }
    int ballX=int(h.x), ballY=HoopsLaunchY;
    if(h.phase==Shot::Air) {
        ballX=int(h.x+(targetX-h.x)*flight);
        ballY=int(HoopsLaunchY+(targetY-HoopsLaunchY)*flight-285*flight*(1-flight));
    } else if(result) {
        constexpr float FloorTime=0.53f;
        const float fall=std::min(1.0f,h.time/FloorTime);
        const float bounce=std::max(0.0f,h.time-FloorTime);
        ballX=targetX+(made?int(h.time*22):side*int(h.time*62));
        constexpr int BounceY=HoopsFeetY-15; // Contact is at the bottom of the ball.
        ballY=targetY+int((BounceY-targetY)*fall*(0.75f+0.25f*fall)+bounce*(540*bounce-150));
    }

    // Keep the static perimeter and header out of the dirty bands during play.
    // The ball painter writes directly within this region to blend its edge.
    if(!firstFrame_)g.setClip(92,43,282,396);
    hoopsCourt(g);
    g.textCentered(CX,27,"H O O P S",HoopsLight,2,true);
    char points[12];
    std::snprintf(points,sizeof(points),"%d",h.score);
    g.textCentered(CX,64,points,made?HoopsMint:HoopsLight,h.score<10000?6:4,true);

    hoopsBackboard(g);
    hoopsNet(g,sway);
    constexpr int TrackY=HoopsFeetY+11;
    if(aiming) {
        g.fillRect(CX-HoopsTravel,TrackY-1,2*HoopsTravel+1,3,HoopsNight);
        g.fillRect(CX-window,TrackY-2,2*window+1,5,onTarget?HoopsMint:rgb(101,164,132));
        const int halfHeight=onTarget?7:4;
        g.fillRect(int(h.x)-2,TrackY-halfHeight,5,2*halfHeight+1,HoopsLight);
    } else if(charging) {
        constexpr int Left=CX-HoopsTravel, Width=2*HoopsTravel+1;
        constexpr int SweetStart=Left+Width*HoopsMinPowerMs/HoopsFullPowerMs;
        constexpr int SweetEnd=Left+Width*HoopsMaxPowerMs/HoopsFullPowerMs;
        const int heldMs=int(std::clamp<int64_t>(nowMs-h.chargeStartedAt,0,HoopsFullPowerMs));
        const auto fill=heldMs>HoopsMaxPowerMs?rgb(255,136,102):Gold;
        pill(g,Left-3,TrackY-7,Width+6,15,HoopsNight);
        g.fillRect(Left,TrackY-2,Width*heldMs/HoopsFullPowerMs,5,fill);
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
        const auto heldMs=nowMs-h.chargeStartedAt;
        if(heldMs<HoopsMinPowerMs)label="HOUD VAST";
        else if(heldMs<=HoopsMaxPowerMs) { label="LAAT LOS!"; labelColor=HoopsMint; }
        else label="TE HARD";
    } else if(result) {
        switch(h.result) {
            case ShotResult::Made: label="RAAK!"; labelColor=HoopsMint; break;
            case ShotResult::OffTarget: label="NAAST!"; break;
            case ShotResult::Short: label="TE ZACHT"; break;
            case ShotResult::Long: label="TE HARD"; break;
        }
    }
    if(label) {
        const int scale=result?3:2;
        const int width=Gfx::textWidth(label,scale,true)+22;
        pill(g,CX-width/2,410,width,28,HoopsNight);
        g.textCentered(CX,424,label,labelColor,scale,true);
    }
    g.clearClip();
}

void Arcade::drawFlight(Gfx &g) const {
    const auto &b=bird_;
    const bool crashed=b.phase==Flight::Crashed;
    if(firstFrame_||crashed)flightGround(g,b.theme);
    g.setClip(0,0,Gfx::W,GroundY);
    flightLandscape(g,b.theme);
    const auto &pipes=b.theme==FlightTheme::Sunset?SunsetPipes:
                      b.theme==FlightTheme::Night?NightPipes:DayPipes;
    const int halfGap=std::max(57,72-b.score);
    for(const auto &gate:b.gates) {
        const int x=int(gate.x);
        if(x-RimOverhang<Gfx::W)
            flightPipe(g,x,gate.center-halfGap,gate.center+halfGap,pipes);
    }
    const float fall=crashed?b.time/CrashTime:0;
    const int birdX=BirdX-int(28*fall*(2-fall));
    const int birdY=int(b.y+(GroundY-BirdRadius-b.y)*fall*fall);
    bird(g,birdX,birdY);
    g.clearClip();
    if(crashed)flightCrash(g,fall);
    flightScore(g,b.score,b.theme);
}

void Arcade::draw(Gfx &g,int64_t nowMs) const {
    if(game_==ArcadeGame::Penalty) {
        penalty_.draw(g,firstFrame_);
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
        } else if(row.game==ArcadeGame::Hoops) hoopsBall(g,x,cy);
        else if(row.game==ArcadeGame::Flappy) bird(g,x,cy,2);
        else if(row.game==ArcadeGame::Penalty) Penalty::drawBall(g,x,cy,15);
        else {
            g.fillRect(x-13,cy-12,26,24,Ink);
            for(int j=0;j<4;++j) {
                g.fillRect(x-12+6*j,cy-9+j%2*6,6,6,Cream);
                g.fillRect(x-12+6*j,cy+3+j%2*6,6,6,Cream);
            }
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
