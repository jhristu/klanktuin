#pragma once
#include "engine/gfx.h"
#include <optional>

namespace kt {

// Native RGB565 adaptation of Tilt-a-tron's Marble Maze (MIT; see LICENSE.upstream).
class Maze {
public:
    explicit Maze(uint32_t best = 0) : best_(best) {}
    void start(uint32_t seed);
    uint16_t step(float xTilt, float yTilt, float seconds);
    void draw(wc::Gfx &gfx, std::optional<int> remainingSeconds = std::nullopt);
    uint32_t best() const { return best_; }
    bool roundInProgress() const { return boardStarted_; }

private:
    static constexpr int MaxSide = 7, MaxCells = MaxSide * MaxSide;
    static constexpr int Patch = 38;
    enum : uint8_t { Cell = 1, East = 2, South = 4, Hole = 8 };
    enum class Phase { Rolling, Falling, Cleared };
    struct Wall { int16_t left, top, right, bottom; };

    uint32_t rng_ = 1;
    uint32_t best_;
    uint8_t cells_[MaxCells]{};
    Wall walls_[2 * MaxCells + 2 * MaxSide]{};
    int wallCount_ = 0, side_ = 0, cellSize_ = 0, left_ = 0, top_ = 0;
    int level_ = 0, start_ = 0, finish_ = 0;
    float x_ = 0, y_ = 0, vx_ = 0, vy_ = 0, radius_ = 0;
    float phaseTime_ = 0, holeX_ = 0, holeY_ = 0;
    Phase phase_ = Phase::Rolling;
    bool boardStarted_ = false;
    bool boardDirty_ = true, marbleVisible_ = false;
    int lastSeconds_ = -1, patchX_ = 0, patchY_ = 0;
    wc::Color underMarble_[Patch * Patch]{};

    unsigned random(unsigned limit);
    int cellX(int i) const;
    int cellY(int i) const;
    int neighbours(int i, int (&out)[4]) const;
    bool open(int a, int b) const;
    int farthest(int from) const;
    void nextBoard();
    void resetBall();
    void collide();
    void drawBoard(wc::Gfx &gfx, bool timed) const;
};

}
