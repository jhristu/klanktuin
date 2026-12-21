#pragma once

#include "engine/gfx.h"
#include "seaside.h"

namespace kt::pixelui {


// Chamfered, span-filled geometry. Corners are in even screen pixels so
// each step is one pixel wide on the same grid as the baked artwork.
inline void chamfer(wc::Gfx &g, int x, int y, int w, int h, int corner, wc::Color color) {
    for (int i = 0; i < corner; i += 2) {
        const int inset = corner - i;
        g.fillRect(x + inset, y + i, w - 2 * inset, 2, color);
        g.fillRect(x + inset, y + h - i - 2, w - 2 * inset, 2, color);
    }
    g.fillRect(x, y + corner, w, h - 2 * corner, color);
}

inline void hud(wc::Gfx &g, int x, int y, int w, int h, wc::Color trim) {
    chamfer(g,x,y,w,h,8,trim);
    chamfer(g,x+2,y+2,w-4,h-4,6,seaside::ink);
}

} // namespace kt::pixelui
