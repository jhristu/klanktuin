#include "display.h"
#include "board/board.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <algorithm>
#include <cstring>
namespace kt {
using wc::Gfx;

bool Display::init() {
    shadow_=static_cast<wc::Color *>(heap_caps_malloc(Gfx::W*Gfx::H*sizeof(wc::Color),MALLOC_CAP_SPIRAM));
    dma_=static_cast<wc::Color *>(heap_caps_malloc(Gfx::W*Gfx::BAND_H*sizeof(wc::Color),MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA));
    return shadow_&&dma_;
}
bool Display::present(Gfx &g) {
    constexpr int ScanPeriodUs=16'667; // 60 Hz
    constexpr int PixelsPerMs=ClockHz/1000*4/16; // QSPI, RGB565
    constexpr int DenseFramePixels=Gfx::W*Gfx::H*2/3;
    struct Transfer { int x,y,width,rows; };
    Transfer transfers[Gfx::BANDS];
    int count=0, pixelsBefore=0, scanHeadStartUs=0;
    const auto *fb=g.pixels();

    // Find changed bands before waiting for TE. Comparing PSRAM buffers mid-push
    // can let the panel scan catch up and show a strip of the old frame.
    for(int band=0;band<Gfx::BANDS;++band) {
        const int y0=band*Gfx::BAND_H, rows=std::min(Gfx::BAND_H,Gfx::H-y0);
        int left,right; Gfx::visibleSpan(band,left,right);
        int x0=right,x1=left;
        if(!valid_){x0=left;x1=right;}
        else {
            // Animated scenes can update just the old and new marble bounds.
            const auto &dirty=g.band(band);
            left=std::max(left,int(dirty.x0));right=std::min(right,int(dirty.x1));
            for(int y=y0;y<y0+rows;++y) for(int x=left;x<right;++x) {
                const int i=y*Gfx::W+x;
                if(fb[i]!=shadow_[i]){x0=std::min(x0,x);x1=std::max(x1,x+1);}
            }
        }
        if(x0>=x1)continue;
        x0&=~1;x1=(x1+1)&~1;
        transfers[count++]={x0,y0,x1-x0,rows};

        // Earliest this band can start on the wire, ignoring commands and copies.
        // Give the scan enough time to finish the band before we touch it.
        const int wireUs=pixelsBefore*1000/PixelsPerMs;
        const int scanUs=(y0+rows)*ScanPeriodUs/Gfx::H;
        scanHeadStartUs=std::max(scanHeadStartUs,scanUs-wireUs);
        pixelsBefore+=(x1-x0)*rows;
    }

    for(int i=0;i<count;++i) {
        const auto &[x,y,width,rows]=transfers[i];
        for(int r=0;r<rows;++r)
            std::memcpy(dma_+r*width,fb+(y+r)*Gfx::W+x,width*sizeof(wc::Color));
        if(i==0&&display_wait_vsync(40)&&pixelsBefore>=DenseFramePixels) {
            // A screen swap can span the whole panel yet finish in less than a
            // scan. Write behind the scan so the new frame appears on its next pass.
            const int delayMs=(scanHeadStartUs+999)/1000+1; // allow for vertical blank
            vTaskDelay(pdMS_TO_TICKS(delayMs)+1); // don't lose a partial tick
        }
        if(display_write(x,y,width,rows,dma_)!=ESP_OK){valid_=false;return false;}
    }

    // Commit the shadow once all writes have completed, outside the transfer burst.
    for(int i=0;i<count;++i) {
        const auto &[x,y,width,rows]=transfers[i];
        for(int r=0;r<rows;++r) {
            const int pos=(y+r)*Gfx::W+x;
            std::memcpy(shadow_+pos,fb+pos,width*sizeof(wc::Color));
        }
    }
    valid_=true;g.clearDirty();return true;
}
}
