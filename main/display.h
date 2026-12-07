#pragma once
#include "engine/gfx.h"
namespace kt {
// UI-owned framebuffer; shadow tracks what reached the panel. Audio never waits on it.
class Display {
public:
    static constexpr int ClockHz=80'000'000;
    bool init();
    bool present(wc::Gfx &gfx);
    void invalidate(){valid_=false;}
private:
    wc::Color *shadow_=nullptr, *dma_=nullptr;
    bool valid_=false;
};
}
