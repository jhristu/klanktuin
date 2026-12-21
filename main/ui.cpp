#include "ui.h"
#include "image_cache.h"
#include "arcade.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace kt {
using wc::Color;
using wc::rgb;
constexpr Color bg = rgb(46,18,24), paper = rgb(255,246,230), panel = rgb(83,35,38);
constexpr Color accent = rgb(246,126,40), highlight = rgb(245,188,48), dim = rgb(196,168,160);
constexpr Color alert = rgb(232,64,72);
constexpr Color edge = rgb(140,66,60), shadow = rgb(24,8,12);
constexpr Color accentSoft = rgb(255,227,203), highlightSoft = rgb(255,240,190);
constexpr Color modeColors[] = {rgb(182,78,26),rgb(156,40,48),rgb(176,120,22)};
constexpr int menuTop = 137, menuStep = 48, menuCount = 5;
int tileWidth(int count) {
    return count >= 8 ? 42 : count == 7 ? 46 : count >= 6 ? 58 : count == 5 ? 66 : 78;
}
static int tileGap(int count) { return count >= 7 ? 4 : 6; }
int trayY(int count) { return count >= 7 ? 333 : count >= 5 ? 337 : 349; }
int tileX(int index, int count) {
    const int w = tileWidth(count), gap = tileGap(count);
    return 233 - (count * w + (count - 1) * gap) / 2 + index * (w + gap) + w / 2;
}
static bool inside(int x, int y, int cx, int cy, int w, int h) {
    return x >= cx-w/2 && x < cx+w/2 && y >= cy-h/2 && y < cy+h/2;
}
static Color shade(Color color, float factor) {
    const uint16_t c=uint16_t(color>>8|color<<8);
    const int r=std::clamp(int(((c>>11)&31)*factor+.5f),0,31);
    const int g=std::clamp(int(((c>>5)&63)*factor+.5f),0,63);
    const int b=std::clamp(int((c&31)*factor+.5f),0,31);
    const uint16_t result=uint16_t((r<<11)|(g<<5)|b);
    return uint16_t(result>>8|result<<8);
}
// Fixed studio light from the upper left, with a half-vector for the glossy
// specular term. Shared by the chooser wheel and its raised centre pivot.
constexpr float lightX=-0.42f, lightY=-0.62f, lightZ=0.66f;
constexpr float halfX=-0.2306f, halfY=-0.3405f, halfZ=0.9110f;
static Color litColor(Color color, float mul, float add) {
    const uint16_t c=uint16_t(color>>8|color<<8);
    const int r=std::clamp(int(((c>>11)&31)*mul+add*31.f+.5f),0,31);
    const int g=std::clamp(int(((c>>5)&63)*mul+add*63.f+.5f),0,63);
    const int b=std::clamp(int((c&31)*mul+add*31.f+.5f),0,31);
    const uint16_t result=uint16_t((r<<11)|(g<<5)|b);
    return uint16_t(result>>8|result<<8);
}
// Nearest of the three wedge boundaries. Distances are perpendicular, so a
// small fixed value gives a clean anti-aliased colour transition with no gap.
static inline void nearestSeam(float dx,float dy,float &seam,float &signedSeam,
                               int &neg,int &pos) {
    seam=1e9f;signedSeam=0.f;neg=0;pos=1;
    const auto test=[&](float projection,float distance,int n,int p) {
        if(projection<=0.f)return;
        const float d=std::fabs(distance);
        if(d<seam){seam=d;signedSeam=distance;neg=n;pos=p;}
    };
    test(0.8660254f*dx+0.5f*dy,-0.5f*dx+0.8660254f*dy,1,2);
    test(-0.8660254f*dx+0.5f*dy,-0.5f*dx-0.8660254f*dy,2,0);
    test(-dy,dx,0,1);
}
static Color blend(Color dst, Color src, unsigned a) {
    const unsigned s=uint16_t(src>>8|src<<8), d=uint16_t(dst>>8|dst<<8);
    const unsigned r=(((s>>11)&31)*a+((d>>11)&31)*(255-a))/255;
    const unsigned g=(((s>>5)&63)*a+((d>>5)&63)*(255-a))/255;
    const unsigned b=((s&31)*a+(d&31)*(255-a))/255;
    const uint16_t result=uint16_t((r<<11)|(g<<5)|b);
    return uint16_t(result>>8|result<<8);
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
void Ui::playCard(int cx,int cy,int w,int h,Color fill,Color border,bool raised) {
    const int radius=std::min(22,w/3);
    if(raised)rounded(cx,cy+5,w,h,radius,shadow);
    rounded(cx,cy,w,h,radius,border?border:edge);
    const int inset=border?3:1;
    rounded(cx,cy,w-2*inset,h-2*inset,radius-inset,fill);
    if(raised&&!border) {
        // The same top light and lower inner shadow as the chooser give the
        // tiles a little thickness without changing their flat play area.
        rounded(cx,cy-h/2+5,w-2*radius,3,2,blend(fill,paper,120));
        rounded(cx,cy+h/2-6,w-2*radius,2,1,blend(fill,shadow,80));
    }
}
void Ui::gameLetter(int tile,int cx,int cy,int width) {
    const int size=width>=100?2:width>=72?1:0;
    image(gameLetters[tile][size],cx,cy,bg);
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
void Ui::completion(int64_t elapsed) {
    // Compact, nonverbal reward; ease out once rather than flash indefinitely.
    const float t=std::clamp(float(elapsed)/650.f,0.f,1.f);
    const int spread=int(8*(1-(1-t)*(1-t)));
    rounded(233,418,38,38,19,accent);
    for(int i=0;i<3;++i) {
        g_.line(223,418+i,230,425+i,bg);
        g_.line(230,425+i,244,411+i,bg);
    }
    for(int side:{-1,1}) {
        rounded(233+side*(34+spread),414,5,5,3,highlight);
        rounded(233+side*(48+spread),423,3,3,2,accent);
    }
}
void Ui::card(int cx, int cy, int w, int h, Color fill, Color border) {
    auto rounded = [&](int width, int height, Color color) {
        const int x = cx-width/2, y = cy-height/2, r = 14;
        g_.fillRect(x+r,y,width-2*r,height,color);
        g_.fillRect(x,y+r,width,height-2*r,color);
        for (int dx : {r, width-r-1}) for (int dy : {r, height-r-1}) g_.fillCircle(x+dx,y+dy,r,color);
    };
    if (border) { rounded(w,h,border); w-=8; h-=8; }
    rounded(w,h,fill);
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
    image(letters[tile][size],cx,cy,bg);
}
void Ui::picture(int id,int cx,int cy) { image(pictures[id],cx,cy,paper); }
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
    // Keep fractional RGB565 levels until the final write. A screen-anchored
    // Bayer pattern breaks up horizontal bands without flickering on redraw.
    constexpr uint8_t bayer[8][8] = {
        { 0,48,12,60, 3,51,15,63}, {32,16,44,28,35,19,47,31},
        { 8,56, 4,52,11,59, 7,55}, {40,24,36,20,43,27,39,23},
        { 2,50,14,62, 1,49,13,61}, {34,18,46,30,33,17,45,29},
        {10,58, 6,54, 9,57, 5,53}, {42,26,38,22,41,25,37,21},
    };
    const Color tint = modeColors[int(mode)];
    const uint16_t start = uint16_t(tint >> 8 | tint << 8);
    constexpr uint16_t end = uint16_t(bg >> 8 | bg << 8);
    constexpr int scale = 1 << 16;
    constexpr int ditherStep = scale / 64;
    auto *pixels = g_.pixels();
    for (int y = 0; y < wc::Gfx::H; ++y) {
        const float fade = 1.f - float(y) / (wc::Gfx::H - 1);
        const int weight = int((72.f / 256.f) * scale * fade * fade + .5f);
        const int base = scale - weight;
        const int r = (start >> 11) * weight + (end >> 11) * base;
        const int g = ((start >> 5) & 63) * weight + ((end >> 5) & 63) * base;
        const int b = (start & 31) * weight + (end & 31) * base;
        Color row[8];
        for (int x = 0; x < 8; ++x) {
            const int bias = ditherStep * bayer[y & 7][x] + ditherStep / 2;
            const uint16_t color = uint16_t(((r + bias) / scale) << 11 |
                                            ((g + bias) / scale) << 5 |
                                            ((b + bias) / scale));
            row[x] = uint16_t(color >> 8 | color << 8);
        }
        for (int x = 0; x < wc::Gfx::W; ++x) pixels[x] = row[x & 7];
        pixels += wc::Gfx::W;
    }
    g_.markAllDirty();
}
void Ui::batteryStatus(int percent) {
    char text[5] = "--";
    if(percent>=0&&percent<=100)std::snprintf(text,sizeof(text),"%d%%",percent);

    constexpr int y=99, iconWidth=31, gap=8, scale=2;
    const int textWidth=wc::Gfx::textWidth(text,scale);
    const int x=233-(iconWidth+gap+textWidth)/2;
    rounded(x+27,y,8,6,2,dim);
    rounded(x+14,y,28,14,4,dim);
    rounded(x+14,y,24,10,2,bg);
    if(percent>0&&percent<=100) {
        const int fill=(22*percent+99)/100;
        g_.fillRect(x+3,y-4,fill,8,accent);
    }
    g_.text(x+iconWidth+gap,y-wc::Gfx::textHeight(scale)/2,text,paper,scale);
}
void Ui::draw(const Model &m,const Settings &s,int64_t now,int batteryPercent) {
    if(m.screen==Screen::ArcadePicker) {
        Arcade::drawPicker(g_);
        return;
    }
    const bool playing=(m.screen==Screen::Play||m.screen==Screen::Win)&&!m.muted&&s.audioOk;
    if(playing)playBackground(m.mode);
    else g_.clear(bg);
    if (m.screen == Screen::Menu) {
        label(Title,233,65,accent);
        batteryStatus(batteryPercent);
        const Label rows[] = {Sound,Brightness,Again,Sleep,Resume};
        for (int i=0;i<menuCount;++i) {
            const int y=menuTop+i*menuStep;
            card(233,y,264,42,panel);
            label(rows[i],i<2?205:233,y,paper);
            if (i<2) for (int k=0;k<3;++k) g_.fillCircle(296+k*15,y,4,k<(i==0?s.volume:s.brightness)?accent:dim);
        }
        return;
    }
    if (m.muted || !s.audioOk) {
        speaker(233,185,dim);
        g_.line(190,143,277,227,alert);
        label(s.audioOk?Muted:AudioError,233,280,paper);
        return;
    }
    if (m.screen == Screen::Choose) {
        // Native-resolution wedges. The height field is flat in the middle and
        // rolls off at the rim and around the hub, so the fixed studio light
        // gives the dial a bevelled, glossy-plastic surface. Neighbouring
        // wedges blend straight into each other; there is no separator groove.
        const auto &colors=modeColors;
        Color *px = g_.pixels();
        constexpr float root3=1.7320508f, outer=233.f, bevel=22.f;
        constexpr int outerSquared=233*233, plateauSquared=211*211;
        // On the flat part of each wedge the normal is constant, so most of
        // the disc can use a pre-lit colour. Only the rim and hub bands need
        // the per-pixel height-field maths below.
        const float flatMul=0.48f+0.88f*lightZ;
        const float flatT=halfZ;
        const float f2=flatT*flatT,f4=f2*f2,f8=f4*f4,f16=f8*f8;
        const float flatAdd=0.62f*f16*f8;
        const Color flatColors[] = {litColor(colors[0],flatMul,flatAdd),
                                    litColor(colors[1],flatMul,flatAdd),
                                    litColor(colors[2],flatMul,flatAdd)};
        constexpr float blendHalf=1.5f;
        for (int y=0;y<wc::Gfx::H;++y) for (int x=0;x<wc::Gfx::W;++x) {
            const int dx=x-233,dy=y-233;
            const int squared=dx*dx+dy*dy;
            if (squared>outerSquared || squared<12*12) continue;
            float seam,signedSeam;
            int negMode,posMode;
            nearestSeam(float(dx),float(dy),seam,signedSeam,negMode,posMode);
            const bool edge=seam<blendHalf;
            const unsigned edgeMix=unsigned(std::clamp(.5f+signedSeam/(2.f*blendHalf),0.f,1.f)*255.f+.5f);
            const int mode=(dy>0&&std::fabs(float(dx))<root3*dy)?2:(dx<0?0:1);
            if(squared>=44*44&&squared<=plateauSquared) {
                px[y*466+x]=edge?blend(flatColors[negMode],flatColors[posMode],edgeMix)
                                :flatColors[mode];
                continue;
            }
            const float radius=std::sqrt(float(squared));
            // Slope of the height field: outer rim falls away, hub grooves in.
            // The cubic terms add a faint bounce light that keeps the rounded
            // edges readable against the dark surround.
            float slope=0.f,bounce=0.f;
            if(radius>outer-bevel) {
                const float t=(radius-(outer-bevel))/bevel;
                slope-=6.f*t*(1.f-t)/bevel;
                bounce=0.09f*t*t*t;
            }
            if(radius<44.f) {
                const float t=std::clamp((radius-22.f)/22.f,0.f,1.f);
                slope+=6.f*t*(1.f-t)/22.f;
                bounce+=0.05f*(1.f-t)*(1.f-t)*(1.f-t);
            }
            // The bevel is shallow, so skipping the normalisation below is
            // visually indistinguishable and saves a square root per pixel.
            const float invR=1.f/radius;
            const float nx=-slope*float(dx)*invR,ny=-slope*float(dy)*invR;
            const float diffuse=std::clamp(nx*lightX+ny*lightY+lightZ,0.f,1.f);
            const float t=std::clamp(nx*halfX+ny*halfY+halfZ,0.f,1.f);
            const float t2=t*t,t4=t2*t2,t8=t4*t4,t16=t8*t8,t24=t16*t8;
            const float mul=std::clamp(0.48f+0.88f*diffuse,0.45f,1.5f);
            const float add=0.62f*t24+bounce;
            px[y*466+x]=edge?blend(litColor(colors[negMode],mul,add),
                                   litColor(colors[posMode],mul,add),edgeMix)
                            :litColor(colors[mode],mul,add);
        }
        rounded(233,234,44,44,22,shadow);
        rounded(233,233,42,42,21,shade(edge,0.92f));
        rounded(233,233,40,40,20,panel);
        const Color engraved[] = {shade(colors[0],0.58f),shade(colors[1],0.58f),
                                  shade(colors[2],0.58f)};
        icon(Headphones,126,152,engraved[0]);
        icon(Headphones,124,150,paper);
        label(Listen,126,214,engraved[0]);
        label(Listen,124,212,paper);
        icon(Book,340,152,engraved[1]);
        icon(Book,338,150,paper);
        label(Read,340,214,engraved[1]);
        label(Read,338,212,paper);
        icon(Blocks,235,322,engraved[2]);
        icon(Blocks,233,320,paper);
        label(Build,235,386,engraved[2]);
        label(Build,233,384,paper);
        return;
    }
    // Back is deliberately large and inside the circular safe area: a flat
    // panel disc with a raised rim.
    constexpr int backX=99,backY=86,backR=26;
    rounded(backX,backY+4,backR*2+2,backR*2+2,backR+1,shadow);
    rounded(backX,backY,backR*2+2,backR*2+2,backR+1,edge);
    rounded(backX,backY,backR*2-2,backR*2-2,backR-1,panel);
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
    chevron(accent);
    g_.markDirty(backX-backR-2,backY-backR-2,2*backR+5,2*backR+9);
    const Color tint=m.mode==Mode::Listen?accent:m.mode==Mode::Read?alert:highlight;
    label(m.mode==Mode::Listen?Listen:m.mode==Mode::Read?Read:Build,255,42,paper);
    rounded(255,62,28,3,2,tint);
    const bool won=m.screen==Screen::Win;
    const float shakeAmount=std::clamp(float(m.shakeUntil-now)/350.f,0.f,1.f);
    const int shake=m.wrong>=0?int(std::sin(now*.06)*5*shakeAmount):0;
    if(m.mode==Mode::Listen) {
        rounded(233,150,108,108,54,accent);
        icon(Headphones,233,154,bg);
        for(int i=0;i<2;++i) {
            const int x=143+i*180+(m.wrong==i?shake:0);
            const bool answer=m.choices[i]==m.target;
            const Color border=won&&answer?accent:m.hint&&answer?highlight:m.wrong==i?alert:0;
            playCard(x,306,152,160,won&&answer?accentSoft:m.hint&&answer?highlightSoft:paper,border);
            gameLetter(m.choices[i],x,306,110);
        }
    } else if(m.mode==Mode::Read) {
        const auto &w=m.current();
        for(int i=0;i<w.length;++i) {
            playCard(tileX(i,w.length),177,tileWidth(w.length),94,m.lit==i?accentSoft:paper,m.lit==i?accent:0);
            gameLetter(w.tiles[i],tileX(i,w.length),177,tileWidth(w.length));
            rounded(tileX(i,w.length),239,5,5,3,m.lit==i?accent:edge);
        }
        for(int i=0;i<2;++i) {
            const int x=143+i*180+(m.wrong==i?shake:0);
            const bool answer=m.pictures[i]==w.picture;
            const Color border=won&&answer?accent:m.hint&&answer?highlight:m.wrong==i?alert:0;
            playCard(x,327,140,140,won&&answer?accentSoft:m.hint&&answer?highlightSoft:paper,border);
            gamePicture(m.pictures[i],x,327,104);
        }
    } else {
        const auto &w=m.current();
        playCard(233,130,118,118,won?accentSoft:paper,won?accent:0);
        gamePicture(w.picture,233,130,96);
        for(int i=0;i<w.length;++i) {
            const int x=tileX(i,w.length),width=tileWidth(w.length);
            const bool placed=i<m.filled;
            const bool next=!won&&i==m.filled;
            const Color border=won?accent:m.lit==i?accent:next?(m.hint?highlight:rgb(176,112,76)):0;
            playCard(x,244,width,82,placed?accentSoft:next?rgb(66,30,33):panel,border,placed);
            if(placed)letter(w.tiles[i],x,244,width);
            else rounded(x,261,16,3,2,next?(m.hint?highlight:accent):edge);
            if(m.used[i]) {
                // Keep a quiet placeholder so the tray doesn't appear to reflow.
                rounded(x,trayY(w.length),width-12,64,16,rgb(34,14,17));
                rounded(x,trayY(w.length),5,5,3,edge);
                continue;
            }
            const bool answer=m.filled<w.length&&m.tray[i]==w.tiles[m.filled];
            const int tx=x+(m.wrong==i?shake:0);
            playCard(tx,trayY(w.length),width,82,m.hint&&answer?highlightSoft:paper,
                     m.hint&&answer?highlight:m.wrong==i?alert:0);
            letter(m.tray[i],tx,trayY(w.length),width);
        }
        if(!won)for(int i=0;i<w.length;++i) {
            const int x=233+(2*i-w.length+1)*10;
            rounded(x,411,i==m.filled?8:6,i==m.filled?8:6,4,i<m.filled?accent:i==m.filled?highlight:edge);
        }
    }
    if(won)completion(now-m.winStarted);
}
UiAction Ui::tap(Model &m,const Settings &s,int x,int y,int64_t now) {
    if(m.screen==Screen::Menu) {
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
        const int dx=x-233,dy=y-233,r2=dx*dx+dy*dy;
        if(r2>233*233||r2<32*32)return UiAction::None;
        float deg=std::atan2(float(dy),float(dx))*57.2957795f;
        if(deg<0)deg+=360;
        m.start(deg>=30&&deg<150?Mode::Build:deg>=150&&deg<270?Mode::Listen:Mode::Read,now);
        return UiAction::None;
    }
    if(inside(x,y,99,86,60,60)){m.choose();return UiAction::None;}
    if(m.screen==Screen::Win)return UiAction::None;
    if(m.mode==Mode::Listen) {
        if(inside(x,y,233,152,120,120))m.replay();
        for(int i=0;i<2;++i)if(inside(x,y,143+i*180,306,152,164))m.answer(i,now);
    } else if(m.mode==Mode::Read) {
        for(int i=0;i<m.current().length;++i)if(inside(x,y,tileX(i,m.current().length),177,tileWidth(m.current().length),94))m.hearTile(i,false,now);
        for(int i=0;i<2;++i)if(inside(x,y,143+i*180,327,140,140))m.answer(i,now);
    } else {
        if(inside(x,y,233,130,118,118))m.replay();
        for(int i=0;i<m.current().length;++i) {
            if(inside(x,y,tileX(i,m.current().length),trayY(m.current().length),tileWidth(m.current().length),82))m.answer(i,now);
            if(inside(x,y,tileX(i,m.current().length),244,tileWidth(m.current().length),82))m.hearTile(i,true,now);
        }
    }
    return UiAction::None;
}
}
