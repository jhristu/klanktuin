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
constexpr struct { ArcadeGame game; const char *name; } PickerGames[]={
    {ArcadeGame::Maze,"KNIKKERS"},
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
