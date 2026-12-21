#pragma once
#include "content.h"
#include "engine/gfx.h"
#include "ui.h"
#include "seaside.h"

namespace kt {
inline void drawArcadeArt(wc::Gfx &gfx, const ArcadeArt &art, int x = 0, int y = 0) {
    constexpr int PaletteBytes = 256 * sizeof(wc::Color);
    const auto *data = assets + art.offset;
    gfx.blitIndexed2x(data + PaletteBytes, reinterpret_cast<const wc::Color *>(data), art.w, art.h,
                     x + 2 * art.x, y + 2 * art.y, art.masked);
}

inline void drawBreakIntro(wc::Gfx &gfx, int opacity) {
    const auto fade = [opacity](wc::Color color) -> wc::Color {
        const uint16_t raw = (color << 8) | (color >> 8);
        const uint16_t r = (((raw >> 11) * opacity + 127) / 255) << 11;
        const uint16_t g = ((((raw >> 5) & 63) * opacity + 127) / 255) << 5;
        const uint16_t b = ((raw & 31) * opacity + 127) / 255;
        const uint16_t faded = r | g | b;
        return (faded << 8) | (faded >> 8);
    };
    Ui ui(gfx);
    gfx.clear(fade(seaside::sand));
    ui.rounded(233,233,324,152,42,fade(seaside::cream));
    ui.label(TimeForGame,233,206,fade(seaside::muted));
    ui.label(GameBreak,233,255,fade(seaside::ink));
    gfx.fillCircle(214,335,6,fade(seaside::glass));
    gfx.fillCircle(233,335,6,fade(seaside::coral));
    gfx.fillCircle(252,335,6,fade(seaside::sun));
}
}
