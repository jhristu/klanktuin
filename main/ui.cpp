#include "ui.h"
#include "image_cache.h"
#include "arcade.h"
#include "seaside.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace kt {
using wc::Color;
using namespace seaside;
constexpr Color modeColors[] = {glass, coral, sun};
constexpr int menuTop = 137, menuStep = 48, menuCount = 5;
constexpr int moreX = 337, moreY = 92, moreW = 56, moreH = 40;
constexpr int timingPracticeY = 177, timingBreakY = 305, timingBackY = 416;
constexpr int timingOptionW = 94, timingOptionH = 58, timingOptionStep = 102;
constexpr int listenReplayY = 125, listenReplaySize = 88, listenCardSize = 106;
static int listenCardX(int index) { return 174+(index%2)*118; }
static int listenCardY(int index) { return 232+(index/2)*118; }
constexpr int readTileY = 163, readCardSize = 96;
static int readCardX(int index) { return 174+(index%2)*118; }
static int readCardY(int index) { return 278+(index/2)*108; }
int tileWidth(int count) {
    return count >= 8 ? 42 : count == 7 ? 46 : count >= 6 ? 58 : count == 5 ? 66 : 78;
}
static int tileGap(int count) { return count >= 7 ? 4 : 6; }
static int tileSpan(int count) { return count * tileWidth(count) + (count - 1) * tileGap(count); }
int trayY(int count) { return count >= 7 ? 333 : count >= 5 ? 337 : 349; }
int tileX(int index, int count) {
    const int w = tileWidth(count), gap = tileGap(count);
    return 233 - tileSpan(count) / 2 + index * (w + gap) + w / 2;
}
static bool inside(int x, int y, int cx, int cy, int w, int h) {
    return x >= cx-w/2 && x < cx+w/2 && y >= cy-h/2 && y < cy+h/2;
}
static int tapDepth(const TapAnimation &tap,int64_t now) {
    if(tap.control==TapControl::None||now<tap.started)return 0;
    // Bottomed out the moment the finger lands, so a lift can only travel up.
    if(tap.releasedAt<0)return 8;
    const int64_t sinceRelease=now-tap.releasedAt;
    if(sinceRelease>=TapAnimation::DurationMs)return 0;
    const float t=float(sinceRelease)/TapAnimation::DurationMs;
    return std::max(1,int(8*(1-t*t*(3-2*t))+.5f));
}
static Color blend(Color dst, Color src, unsigned a) {
    const unsigned s=uint16_t(src>>8|src<<8), d=uint16_t(dst>>8|dst<<8);
    const unsigned r=(((s>>11)&31)*a+((d>>11)&31)*(255-a))/255;
    const unsigned g=(((s>>5)&63)*a+((d>>5)&63)*(255-a))/255;
    const unsigned b=((s&31)*a+(d&31)*(255-a))/255;
    const uint16_t result=uint16_t((r<<11)|(g<<5)|b);
    return uint16_t(result>>8|result<<8);
}

static Mode dialSector(int dx,int dy) {
    if(256*dy>=148*std::abs(dx))return Mode::Build;
    return dx<0?Mode::Listen:Mode::Read;
}

constexpr int dialHubRadius = 32;
static std::optional<Mode> dialHit(int x,int y) {
    const int dx=x-wc::Gfx::CX,dy=y-wc::Gfx::CY,r2=dx*dx+dy*dy;
    if(r2>233*233||r2<dialHubRadius*dialHubRadius)return {};
    return dialSector(dx,dy);
}

static void drawMenuSurface(wc::Gfx &g,int pressed,bool dial) {
    // All three colors share one convex surface, lit directly over its center.
    // Sample its height by squared radius so the inner loop needs no sqrt.
    constexpr int radius=wc::Gfx::R;
    int height[257];
    for(int i=0;i<=256;++i)height[i]=int(radius*std::sqrt(1.f-i/256.f));
    constexpr int dither[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
    Color shades[3][64];
    const int surfaces=dial?3:1;
    for(int i=0;i<surfaces;++i)for(int j=0;j<64;++j) {
        const int light=j-32-(pressed==i?9:0);
        shades[i][j]=blend(dial?modeColors[i]:canvas,light<0?ink:cream,std::abs(light)*(dial?5:3));
    }
    g.clear(seam);
    auto *pixels=g.pixels();
    for(int y=0;y<wc::Gfx::H;++y)for(int x=0;x<wc::Gfx::W;++x) {
        const int dx=x-wc::Gfx::CX,dy=y-wc::Gfx::CY,r2=dx*dx+dy*dy;
        if(r2>radius*radius)continue;
        const int mode=dial?int(dialSector(dx,dy)):0;
        const int z=height[r2*256/(radius*radius)];
        const int diffuse=2*z;
        const int reflection=std::max(0,200-r2/65);
        const int shade=275+diffuse+reflection*reflection/190;
        pixels[y*wc::Gfx::W+x]=shades[mode][std::clamp((shade+dither[y%4][x%4])/16,0,63)];
    }
}

void Ui::menuBackground() {
    drawMenuSurface(g_,-1,false);
}

void Ui::menuKey(int cx,int cy,int w,int h,Color color) {
    // A pill's short axis curves most sharply. Keep the shading symmetric
    // about the label and blend its rounded ends into the lit backdrop.
    const float r=h*.5f, straight=w*.5f-r;
    for(int row=0;row<h;++row) {
        const float dy=row+.5f-r;
        const float half=straight+std::sqrt(r*r-dy*dy);
        const int span=int(half);
        const float accent=44*dy*dy/(r*r);
        const int band=int(accent)/8*8;
        const Color high=blend(color,ink,band), low=blend(color,ink,band+8);
        constexpr int order[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
        const int fraction=int(2*(accent-band));
        const int y=cy-h/2+row;
        if(y<0||y>=wc::Gfx::H)continue;
        auto *line=g_.pixels()+y*wc::Gfx::W;
        for(int x=std::max(0,cx-span);x<std::min(wc::Gfx::W,cx+span);++x)
            line[x]=order[row%4][x%4]<fraction?low:high;
        const unsigned coverage=unsigned((half-span)*255);
        for(int x:{cx-span-1,cx+span}) {
            if(x>=0&&x<wc::Gfx::W)
                line[x]=blend(line[x],high,coverage);
        }
    }
    g_.markDirty(cx-w/2-1,cy-h/2,w+2,h);
}

void Ui::rounded(int cx,int cy,int w,int h,int radius,Color color) {
    const int x0=cx-w/2, y0=cy-h/2;
    const float hw=w*.5f, hh=h*.5f;
    const float r=std::min<float>(radius,std::min(hw,hh));
    auto *fb=g_.pixels();
    for(int y=std::max(0,y0);y<std::min(466,y0+h);++y) {
        const float qy=std::abs(y-y0+.5f-hh)-(hh-r);
        for(int x=std::max(0,x0);x<std::min(466,x0+w);++x) {
            const float qx=std::abs(x-x0+.5f-hw)-(hw-r);
            const float distance=(qx>0&&qy>0?std::sqrt(qx*qx+qy*qy):std::max(qx,qy))-r;
            if(distance>=.5f)continue;
            auto &dst=fb[y*466+x];
            dst=distance<=-.5f?color:blend(dst,color,unsigned((.5f-distance)*255));
        }
    }
    g_.markDirty(x0,y0,w,h);
}
void Ui::playCard(int cx,int cy,int w,int h,Color fill,Color border,bool raised,int press) {
    // A pressed card sinks into its own footprint: it keeps its centre and loses
    // height evenly top and bottom instead of sliding down out of its row.
    h-=press;
    if(raised&&!press)rounded(cx,cy+3,w,h,16,seam);
    if(border)rounded(cx,cy,w,h,16,border);
    const int inset=border?3:0;
    rounded(cx,cy,w-2*inset,h-2*inset,16-inset,fill);
}
void Ui::gameLetter(int tile,int cx,int cy,int width) {
    const int size=width>=100?2:width>=72?1:0;
    image(gameLetters[tile][size],cx,cy,ink);
}
void Ui::gamePicture(int id,int cx,int cy,int size) {
    // Bilinear, premultiplied-alpha scaling from the original artwork. No
    // larger copies of all 250 images in flash, and no per-frame heap allocation.
    const auto &im=pictures[id];
    const auto *source=imagePixels(im);
    if(!source)return;
    const auto *src=reinterpret_cast<const Color *>(source);
    const auto *alpha=source+im.w*im.h*2;
    auto *fb=g_.pixels();
    const int x0=cx-size/2,y0=cy-size/2;
    constexpr uint32_t denominator=255u*65536u;
    for(int y=0;y<size;++y) {
        if(y0+y<0||y0+y>=466)continue;
        const int sy=std::clamp((2*y+1)*int(im.h)*128/size-128,0,(int(im.h)-1)*256);
        const int iy=sy>>8,fy=sy&255,ny=std::min(iy+1,int(im.h)-1);
        for(int x=0;x<size;++x) {
            if(x0+x<0||x0+x>=466)continue;
            const int sx=std::clamp((2*x+1)*int(im.w)*128/size-128,0,(int(im.w)-1)*256);
            const int ix=sx>>8,fx=sx&255,nx=std::min(ix+1,int(im.w)-1);
            const int positions[]={iy*im.w+ix,iy*im.w+nx,ny*im.w+ix,ny*im.w+nx};
            const unsigned weights[]={unsigned((256-fx)*(256-fy)),unsigned(fx*(256-fy)),
                                      unsigned((256-fx)*fy),unsigned(fx*fy)};
            uint32_t a=0,r=0,g=0,b=0;
            for(int k=0;k<4;++k) {
                const uint32_t coverage=alpha[positions[k]]*weights[k];
                const Color raw=src[positions[k]];
                const uint16_t c=uint16_t(raw>>8|raw<<8);
                a+=coverage;r+=((c>>11)&31)*coverage;g+=((c>>5)&63)*coverage;b+=(c&31)*coverage;
            }
            if(!a)continue;
            auto &dst=fb[(y0+y)*466+x0+x];
            const uint16_t d=uint16_t(dst>>8|dst<<8);
            r=(r+((d>>11)&31)*(denominator-a))/denominator;
            g=(g+((d>>5)&63)*(denominator-a))/denominator;
            b=(b+(d&31)*(denominator-a))/denominator;
            const uint16_t result=uint16_t((r<<11)|(g<<5)|b);
            dst=uint16_t(result>>8|result<<8);
        }
    }
    g_.markDirty(x0,y0,size,size);
}
void Ui::completion(int64_t elapsed,int cy) {
    // Compact, nonverbal reward; ease out once rather than flash indefinitely.
    const float t=std::clamp(float(elapsed)/650.f,0.f,1.f);
    const int spread=int(8*(1-(1-t)*(1-t)));
    rounded(233,cy,38,38,19,focus);
    for(int i=0;i<3;++i) {
        g_.line(223,cy+i,230,cy+7+i,cream);
        g_.line(230,cy+7+i,244,cy-7+i,cream);
    }
    for(int side:{-1,1}) {
        rounded(233+side*(34+spread),cy-4,5,5,3,ochre);
        rounded(233+side*(48+spread),cy+5,3,3,2,focus);
    }
}
void Ui::image(const Image &im, int cx, int cy, Color ink) {
    const uint8_t *source = imagePixels(im);
    if (!source) return;
    const int x0 = cx-im.w/2, y0 = cy-im.h/2;
    const auto *pixels = reinterpret_cast<const Color *>(source);
    const uint8_t *alpha = im.mask ? source : source + im.w*im.h*2;
    Color *dest = g_.pixels();
    for (int y = 0; y < im.h; ++y) {
        if (y0+y < 0 || y0+y >= wc::Gfx::H) continue;
        for (int x = 0; x < im.w; ++x) {
            if (x0+x < 0 || x0+x >= wc::Gfx::W) continue;
            const int i = y*im.w+x;
            const unsigned a = alpha[i];
            if (!a) continue;
            Color &d = dest[(y0+y)*wc::Gfx::W+x0+x];
            const Color s = im.mask ? ink : pixels[i];
            if (a == 255) { d=s; continue; }
            const unsigned fs = uint16_t(s>>8 | s<<8), bs = uint16_t(d>>8 | d<<8);
            const unsigned r = (((fs>>11)&31)*a+((bs>>11)&31)*(255-a))/255;
            const unsigned g = (((fs>>5)&63)*a+((bs>>5)&63)*(255-a))/255;
            const unsigned b = ((fs&31)*a+(bs&31)*(255-a))/255;
            const uint16_t o = uint16_t((r<<11)|(g<<5)|b);
            d = uint16_t(o>>8 | o<<8);
        }
    }
    g_.markDirty(x0,y0,im.w,im.h);
}
void Ui::label(Label id,int cx,int cy,Color ink) { image(labels[id],cx,cy,ink); }
void Ui::icon(Icon id,int cx,int cy,Color ink) { image(icons[id],cx,cy,ink); }
void Ui::letter(int tile,int cx,int cy,int width) {
    const int size = width >= 90 ? 2 : width >= 72 ? 1 : 0;
    image(letters[tile][size],cx,cy,ink);
}
void Ui::picture(int id,int cx,int cy) { image(pictures[id],cx,cy,cream); }
void Ui::speaker(int cx,int cy,Color ink) {
    // Speaker cone, opening to the right.
    g_.fillRect(cx-30,cy-11,16,22,ink);
    for(int i=0;i<18;++i) g_.vline(cx-14+i,cy-11-i,22+2*i,ink);
    // Two rounded sound waves instead of a play-style chevron, supersampled
    // so the tips stay smooth like the bitmap icons.
    constexpr float limit=58.f*0.0174532925f;
    const float slope=std::tan(limit);
    for(int wave=0;wave<2;++wave) {
        const int r0=14+wave*16, r1=r0+4;
        const int x0=cx+3, y0=cy-r1-1, w=r1+2, h=2*r1+3;
        for(int y=y0;y<y0+h;++y) {
            if(y<0||y>=wc::Gfx::H)continue;
            for(int x=x0;x<x0+w;++x) {
                if(x<0||x>=wc::Gfx::W)continue;
                int hits=0;
                for(int sy=0;sy<4;++sy) for(int sx=0;sx<4;++sx) {
                    const float px=float(x-cx-3)+(sx+.5f)*.25f;
                    const float py=float(y-cy)+(sy+.5f)*.25f;
                    const float d=std::sqrt(px*px+py*py);
                    if(d>=r0&&d<=r1&&std::abs(py)<=slope*px)++hits;
                }
                if(!hits)continue;
                auto &dst=g_.pixels()[y*wc::Gfx::W+x];
                dst=hits==16?ink:blend(dst,ink,unsigned(hits*255/16));
            }
        }
        g_.markDirty(x0,y0,w,h);
    }
}
void Ui::playBackground(Mode mode) {
    g_.clear(modeColors[int(mode)]);
    g_.fillCircle(233,233,225,canvas);
}
void Ui::batteryStatus(int percent, PowerState power, int64_t now, bool wifiConnected) {
    char text[5] = "--";
    if(percent>=0&&percent<=100)std::snprintf(text,sizeof(text),"%d%%",percent);

    constexpr int y=99, iconWidth=31, gap=8, scale=2;
    const int textWidth=wc::Gfx::textWidth(text,scale);
    const int x=233-(iconWidth+gap+textWidth)/2+(wifiConnected?17:0);
    if(wifiConnected) {
        // Two arcs and the signal dot, aligned with the battery gauge.
        const int cx=x-23,cy=y+6;
        for(int dy=-16;dy<=3;++dy)for(int dx=-13;dx<=13;++dx) {
            int hits=0;
            for(int sy=0;sy<4;++sy)for(int sx=0;sx<4;++sx) {
                const float px=dx+(sx+.5f)*.25f,py=dy+(sy+.5f)*.25f;
                const float r2=px*px+py*py;
                if(r2<7||(-py>.76f*std::abs(px)&&
                   ((r2>=30&&r2<73)||(r2>=132&&r2<210))))++hits;
            }
            if(!hits)continue;
            auto &dst=g_.pixels()[(cy+dy)*wc::Gfx::W+cx+dx];
            dst=blend(dst,focus,unsigned(hits*255/16));
        }
        g_.markDirty(cx-13,cy-16,27,20);
    }
    const bool pluggedIn=power!=PowerState::Battery;
    g_.fillRect(x+28,y-3,4,6,pluggedIn?ink:muted);
    if(pluggedIn) {
        rounded(x+15,y,30,16,4,ink);
        g_.fillRect(x+2,y-6,26,12,cream);
        if(percent>=0&&percent<=100) {
            const int fill=(26*percent+50)/100;
            const int extra=power==PowerState::Charging?(26-fill)*chargeStep(now)/2:0;
            if(fill)g_.fillRect(x+2,y-6,fill,12,focus);
            if(extra)g_.fillRect(x+2+fill,y-6,extra,12,wc::rgb(67,156,153));
        }
        // Outline the bolt so it stays legible across both halves of the gauge.
        constexpr int left[]={16,15,14,13,12,11,10,9,14,13,13,12,12,11};
        constexpr int right[]={20,19,18,17,16,21,20,19,18,17,16,15,14,13};
        for(int i=0;i<14;++i)
            g_.fillRect(x+left[i]-1,y-8+i,right[i]-left[i]+2,3,ink);
        for(int i=0;i<14;++i)
            g_.fillRect(x+left[i],y-7+i,right[i]-left[i],1,cream);
    } else {
        rounded(x+15,y,30,14,4,muted);
        rounded(x+15,y,26,10,2,cream);
        if(percent>0&&percent<=100) {
            const int fill=(22*percent+99)/100;
            g_.fillRect(x+3,y-4,fill,8,focus);
        }
    }
    g_.text(x+iconWidth+gap,y-wc::Gfx::textHeight(scale)/2,text,muted,scale);
}
void Ui::drawTiming(const SessionTiming &timing) {
    g_.clear(canvas);
    label(BreakSettings,233,55,ink);
    const auto drawOptions=[&](int y,const char *label,Duration selected) {
        g_.textCentered(233,y-51,label,ink,2,true);
        constexpr const char *names[] = {"KORT","MIDDEL","LANG"};
        for(int i=0;i<int(Duration::Count);++i) {
            const auto duration=static_cast<Duration>(i);
            const int x=233+(i-1)*timingOptionStep;
            const bool active=duration==selected;
            playCard(x,y,timingOptionW,timingOptionH,active?glass:cream,active?focus:0,false);
            g_.textCentered(x,y-11,names[i],ink,2,true);
            char time[16];
            const int seconds=durationSeconds(duration);
            if(seconds<60)std::snprintf(time,sizeof(time),"%d SEC",seconds);
            else std::snprintf(time,sizeof(time),"%d MIN",seconds/60);
            g_.textCentered(x,y+11,time,muted,2,false);
        }
    };
    drawOptions(timingPracticeY,"OEFENTIJD TOT PAUZE",timing.practice);
    drawOptions(timingBreakY,"PAUZEDUUR",timing.arcadeBreak);
    playCard(233,timingBackY,144,36,cream,0,false);
    g_.textCentered(233,timingBackY,"TERUG",ink,2,true);
}
void Ui::draw(const Model &m,const Settings &s,int64_t now,int batteryPercent,
              PowerState power,std::optional<ArcadeGame> pickerPressed) {
    if(m.screen==Screen::ArcadePicker) {
        Arcade::drawPicker(g_,pickerPressed);
        return;
    }
    if(m.screen==Screen::Timing) {
        drawTiming(m.timing);
        return;
    }
    if (m.screen == Screen::Menu) {
        menuBackground();
        label(Title,233,55,ink);
        batteryStatus(batteryPercent,power,now,s.wifiConnected);
        menuKey(moreX,moreY,44,28,cream);
        for(int dx:{-9,0,9})g_.fillCircle(moreX+dx,moreY,2,ink);
        constexpr Label rows[menuCount] = {Sound,Brightness,Again,Sleep,Resume};
        for (int i=0;i<menuCount;++i) {
            const int y=menuTop+i*menuStep;
            menuKey(233,y,264,42,i==menuCount-1?glass:cream);
            label(rows[i],i<2?186:233,y,ink);
            if (i<2) {
                const int level=i==0?s.volume:s.brightness;
                for (int k=0;k<3;++k)
                    rounded(276+k*21,y,16,8,4,k<level?focus:seam);
            }
        }
        return;
    }
    const bool playing=(m.screen==Screen::Play||m.screen==Screen::Win)&&!m.muted&&s.audioOk;
    if(playing)playBackground(m.mode);
    else g_.clear(canvas);
    if (m.muted || !s.audioOk) {
        speaker(233,185,muted);
        g_.line(190,143,277,227,error);
        label(s.audioOk?Muted:AudioError,233,280,ink);
        return;
    }
    if (m.screen == Screen::Choose) {
        const auto &tap=m.tapAnimation();
        const int pressed=tap.control==TapControl::Dial&&tap.releasedAt<0?tap.index:-1;
        drawMenuSurface(g_,pressed,true);
        const auto key=[&](Mode mode, Icon symbol, Label title, int x, int y) {
            if(int(mode)==pressed)y+=3;
            icon(symbol,x,y,ink);
            label(title,x,y+62,ink);
        };
        key(Mode::Listen,Headphones,Listen,124,150);
        key(Mode::Read,Book,Read,338,150);
        key(Mode::Build,Blocks,Build,233,320);
        return;
    }
    constexpr int backX=99,backY=86;
    const Color tint=modeColors[int(m.mode)];
    rounded(backX,backY,52,48,24,cream);
    // Bold, round-capped chevron, supersampled to keep the tips smooth.
    constexpr float half=2.2f;
    const auto distance=[&](float px,float py,float ax,float ay,float bx,float by) {
        const float dx=bx-ax,dy=by-ay;
        const float t=std::clamp(((px-ax)*dx+(py-ay)*dy)/(dx*dx+dy*dy),0.f,1.f);
        const float qx=ax+t*dx-px,qy=ay+t*dy-py;
        return std::sqrt(qx*qx+qy*qy);
    };
    const auto chevron=[&](Color ink) {
        const int cx0=backX-10,cy0=backY-16,cw=21,ch=33;
        for(int y=cy0;y<cy0+ch;++y) {
            if(y<0||y>=wc::Gfx::H)continue;
            for(int x=cx0;x<cx0+cw;++x) {
                if(x<0||x>=wc::Gfx::W)continue;
                int hits=0;
                for(int sy=0;sy<4;++sy)for(int sx=0;sx<4;++sx) {
                    const float px=float(x)+(sx+.5f)*.25f,py=float(y)+(sy+.5f)*.25f;
                    if(std::min(distance(px,py,backX-7,backY,backX+7,backY-13),
                                distance(px,py,backX-7,backY,backX+7,backY+13))<=half)
                        ++hits;
                }
                if(!hits)continue;
                auto &dst=g_.pixels()[y*wc::Gfx::W+x];
                dst=hits==16?ink:blend(dst,ink,unsigned(hits*255/16));
            }
        }
    };
    chevron(focus);
    rounded(233,42,154,42,21,tint);
    label(m.mode==Mode::Listen?Listen:m.mode==Mode::Read?Read:Build,233,42,ink);
    const bool won=m.screen==Screen::Win;
    const float shakeAmount=std::clamp(float(m.shakeUntil-now)/350.f,0.f,1.f);
    const int shake=m.wrong>=0?int(std::sin(now*.06)*5*shakeAmount):0;
    const auto &tap=m.tapAnimation();
    const int depth=tapDepth(tap,now);
    const bool held=tap.releasedAt<0;
    const auto dip=[&](TapControl control,int index=0) {
        return tap.control==control&&tap.index==index?depth:0;
    };
    // The rim is the only part of the card a thumb doesn't cover, so contact shows
    // there: a muted edge, distinct from the focus, hint and error outcome borders.
    const auto rim=[&](TapControl control,int index,Color border) {
        return held&&tap.control==control&&tap.index==index?muted:border;
    };
    if(m.mode==Mode::Listen) {
        playCard(233,listenReplayY,listenReplaySize,listenReplaySize,tint,
                 rim(TapControl::Replay,0,tint),true,dip(TapControl::Replay));
        icon(Headphones,233,listenReplayY+4,ink);
        for(int i=0;i<ListenChoiceCount;++i) {
            const int x=listenCardX(i)+(m.wrong==i?shake:0),y=listenCardY(i);
            const bool answer=m.choices[i]==m.target;
            const Color border=won&&answer?focus:m.hint&&answer?ochre:m.wrong==i?error:0;
            playCard(x,y,listenCardSize,listenCardSize,won&&answer?glass:m.hint&&answer?sun:cream,
                     rim(TapControl::Answer,i,border),true,dip(TapControl::Answer,i));
            gameLetter(m.choices[i],x,y,listenCardSize);
        }
    } else if(m.mode==Mode::Read) {
        const auto &w=m.current();
        const int shelfWidth=tileSpan(w.length)+16;
        rounded(233,readTileY+6,shelfWidth,114,16,seam);
        for(int i=0;i<w.length;++i) {
            const int x=tileX(i,w.length);
            playCard(x,readTileY,tileWidth(w.length),94,m.lit==i?glass:cream,
                     rim(TapControl::WordTile,i,m.lit==i?focus:0),true,dip(TapControl::WordTile,i));
            gameLetter(w.tiles[i],x,readTileY,tileWidth(w.length));
            rounded(x,readTileY+62,5,5,3,m.lit==i?focus:muted);
        }
        for(int i=0;i<ReadChoiceCount;++i) {
            const int x=readCardX(i)+(m.wrong==i?shake:0),y=readCardY(i);
            const bool answer=m.pictures[i]==w.picture;
            const Color border=won&&answer?focus:m.hint&&answer?ochre:m.wrong==i?error:0;
            playCard(x,y,readCardSize,readCardSize,won&&answer?glass:m.hint&&answer?sun:cream,
                     rim(TapControl::Answer,i,border),true,dip(TapControl::Answer,i));
            gamePicture(m.pictures[i],x,y,76);
        }
    } else {
        const auto &w=m.current();
        playCard(233,130,118,118,won?glass:cream,
                 rim(TapControl::Replay,0,won?focus:0),true,dip(TapControl::Replay));
        gamePicture(w.picture,233,130,96);
        // Keep the correct letter in the tray for its dip, then show it in the word.
        const bool placing=depth&&tap.control==TapControl::Answer&&m.used[tap.index];
        const int visibleFilled=m.filled-placing;
        const int shelfWidth=tileSpan(w.length)+16;
        rounded(233,245,shelfWidth,94,16,seam);
        for(int i=0;i<w.length;++i) {
            const int x=tileX(i,w.length),width=tileWidth(w.length);
            const bool placed=i<visibleFilled;
            const bool next=!won&&i==visibleFilled;
            const Color border=won||m.lit==i?focus:next?(m.hint?ochre:focus):0;
            playCard(x,244,width,82,placed?glass:next?cream:canvas,
                     rim(TapControl::WordTile,i,border),placed,dip(TapControl::WordTile,i));
            if(placed)letter(w.tiles[i],x,244,width);
            else {
                const int count=tileLetterCounts[w.tiles[i]];
                const int markWidth=count==1?16:8;
                const Color color=next?(m.hint?ochre:focus):seam;
                for(int j=0;j<count;++j)
                    rounded(x+(2*j+1-count)*6,261,markWidth,3,2,color);
            }
            if(m.used[i]&&!(placing&&tap.index==i)) {
                // Keep a quiet placeholder so the tray doesn't appear to reflow.
                rounded(x,trayY(w.length),width-12,64,16,seam);
                rounded(x,trayY(w.length),5,5,3,muted);
                continue;
            }
            const bool answer=m.matchesNextTile(i);
            const int tx=x+(m.wrong==i?shake:0);
            const int ty=trayY(w.length);
            playCard(tx,ty,width,82,m.hint&&answer?sun:cream,
                      rim(TapControl::Answer,i,m.hint&&answer?ochre:m.wrong==i?error:0),true,
                      dip(TapControl::Answer,i));
            letter(m.tray[i],tx,ty,width);
        }
        if(!won)for(int i=0;i<w.length;++i) {
            const int x=233+(2*i-w.length+1)*10;
            rounded(x,411,i==visibleFilled?8:6,i==visibleFilled?8:6,4,i<visibleFilled?focus:i==visibleFilled?ochre:seam);
        }
    }
    if(won)completion(now-m.winStarted,m.mode==Mode::Read?88:418);
}
// The play screen's touch targets, shared by the press and the release.
static TapControl controlAt(const Model &m,int x,int y,int &index) {
    index=0;
    if(m.mode==Mode::Listen) {
        if(inside(x,y,233,listenReplayY,listenReplaySize,listenReplaySize))return TapControl::Replay;
        for(int i=0;i<ListenChoiceCount;++i)
            if(inside(x,y,listenCardX(i),listenCardY(i),listenCardSize,listenCardSize)){index=i;return TapControl::Answer;}
    } else if(m.mode==Mode::Read) {
        const int count=m.current().length;
        for(int i=0;i<count;++i)
            if(inside(x,y,tileX(i,count),readTileY,tileWidth(count),94)){index=i;return TapControl::WordTile;}
        for(int i=0;i<ReadChoiceCount;++i)
            if(inside(x,y,readCardX(i),readCardY(i),readCardSize,readCardSize)){index=i;return TapControl::Answer;}
    } else {
        if(inside(x,y,233,130,118,118))return TapControl::Replay;
        const int count=m.current().length;
        for(int i=0;i<count;++i) {
            const int cx=tileX(i,count),width=tileWidth(count);
            if(!m.used[i]&&inside(x,y,cx,trayY(count),width,82)){index=i;return TapControl::Answer;}
            if(i<m.filled&&inside(x,y,cx,244,width,82)){index=i;return TapControl::WordTile;}
        }
    }
    return TapControl::None;
}
UiAction Ui::tap(Model &m,const Settings &s,int x,int y,int64_t now) {
    if(m.screen==Screen::Timing) {
        if(inside(x,y,233,timingBackY,144,44)) {
            m.menu();
            return UiAction::None;
        }
        for(int i=0;i<int(Duration::Count);++i) {
            const int optionX=233+(i-1)*timingOptionStep;
            const bool practice=inside(x,y,optionX,timingPracticeY,timingOptionW,timingOptionH);
            if(!practice&&!inside(x,y,optionX,timingBreakY,timingOptionW,timingOptionH))continue;
            auto &selected=practice?m.timing.practice:m.timing.arcadeBreak;
            const auto duration=static_cast<Duration>(i);
            if(selected==duration)break;
            selected=duration;
            m.dirty=true;
            return UiAction::TimingChanged;
        }
        return UiAction::None;
    }
    if(m.screen==Screen::Menu) {
        if(inside(x,y,moreX,moreY,moreW,moreH)) {
            m.openTiming();
            return UiAction::None;
        }
        constexpr int FooterTop = 375;
        const int dx=x-wc::Gfx::CX,dy=y-wc::Gfx::CY;
        const bool footer=y>=FooterTop && dx*dx+dy*dy<=wc::Gfx::R*wc::Gfx::R;
        m.trackMenuTap(footer,now);
        if(footer)return UiAction::None;

        // Use contiguous half-step bands rather than the visible card height,
        // so taps in the gaps still register. The final row extends to the
        // blank footer reserved for the hidden maze gesture.
        for(int i=0;i<menuCount;++i) {
            const int rowY=menuTop+i*menuStep;
            const int top=rowY-menuStep/2;
            const int bottom=i==menuCount-1?FooterTop:rowY+menuStep/2;
            if(x<233-132||x>=233+132||y<top||y>=bottom)continue;
            if(i==0)return UiAction::Volume;
            if(i==1)return UiAction::Brightness;
            if(i==2||i==4)m.resume(now);
            if(i==3)return UiAction::Sleep;
            break;
        }
        return UiAction::None;
    }
    if(m.muted||!s.audioOk) {m.menu();return UiAction::None;}
    if(m.screen==Screen::Choose) {
        if(const auto mode=dialHit(x,y))m.start(*mode,now);
        else m.releaseTap(now);
        return UiAction::None;
    }
    if(inside(x,y,99,86,60,60)){m.choose();return UiAction::None;}
    if(m.screen==Screen::Win)return UiAction::None;
    int index=0;
    const auto control=controlAt(m,x,y,index);
    if(control==TapControl::None) {
        m.releaseTap(now);   // A lift off any card still has to come back up.
        return UiAction::None;
    }
    if(control==TapControl::Replay)m.tapReplay(now);
    else if(control==TapControl::Answer)m.answer(index,now);
    else if(control==TapControl::WordTile)m.hearTile(index,m.mode==Mode::Build,now);
    return UiAction::None;
}
void Ui::press(Model &m,const Settings &s,int x,int y,int64_t now) {
    if(m.screen==Screen::Choose&&!m.muted&&s.audioOk) {
        if(const auto mode=dialHit(x,y))m.pressTap(TapControl::Dial,int(*mode),now);
        return;
    }
    if(m.screen!=Screen::Play||m.muted||!s.audioOk)return;
    int index=0;
    const auto control=controlAt(m,x,y,index);
    m.pressTap(control,index,now);
}
}
