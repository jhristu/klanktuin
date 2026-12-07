#pragma once
#include "engine/gfx.h"

namespace kt {
enum class ArcadeGame { Maze };

constexpr bool usesTilt(ArcadeGame game) {
    return game==ArcadeGame::Maze;
}

class Arcade {
public:

    static void drawPicker(wc::Gfx &gfx);
    static bool pick(int x, int y, ArcadeGame &game);
    static ArcadeGame randomGame(uint32_t random);

};
}
