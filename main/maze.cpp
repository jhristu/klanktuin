// Maze generation and rolling physics adapted from PartiallyFrozen/tilt-a-tron,
// games/maze/maze.c. Distributed under LICENSE.upstream.
#include "maze.h"
#include "content.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace kt {
namespace {
using wc::rgb;
constexpr int CX = wc::Gfx::CX, CY = 226;
constexpr auto Black = wc::colors::black;
constexpr auto Ink = rgb(39, 23, 18), Cream = rgb(255, 238, 204);
constexpr auto Gold = rgb(255, 203, 111), Green = rgb(14, 99, 72);
constexpr auto Wood = rgb(194, 149, 89), Plank = rgb(206, 159, 99);
constexpr auto Seam = rgb(176, 132, 76);
constexpr auto GrainLight = rgb(221, 175, 113), GrainDark = rgb(182, 136, 81);
constexpr auto Rail = rgb(100, 54, 29), RailLight = rgb(159, 99, 52);
constexpr float Gravity = 1350.0f, MaxSpeed = 360.0f;

void drawFloor(wc::Gfx &gfx, int x, int y, int size) {
    constexpr int PlankHeight = 14, PlankLength = 92;
    for (int top = y - y % PlankHeight; top < y + size; top += PlankHeight) {
        const int row = top / PlankHeight;
        const int first = (row % 3) * 31 - PlankLength;
        const int band = std::max(y, top);
        const int height = std::min(y + size, top + PlankHeight) - band;
        for (int left = first; left < x + size; left += PlankLength) {
            const int start = std::max(x, left);
            const int width = std::min(x + size, left + PlankLength) - start;
            if (width <= 0) continue;
            const auto color = (row + (left - first) / PlankLength) % 2 ? Wood : Plank;
            gfx.fillRect(start, band, width, height, color);
            if (left == start) gfx.vline(start, band, height, Seam);
        }
        if (top == band) gfx.hline(x, top, size, Seam);
    }

    // Keep the grain fixed to the floor without consuming the board generator's RNG.
    uint32_t grain = uint32_t(x + y * wc::Gfx::W);
    for (int i = 0; i < size * size / 48; ++i) {
        grain = grain * 1664525u + 1013904223u;
        const int px = x + int((grain >> 16) % (size - 1));
        const int py = y + int((grain >> 24) % size);
        const int joint = ((py / PlankHeight) % 3) * 31;
        const int offset = (px - joint + PlankLength) % PlankLength;
        const int width = grain & 1 ? 1 : 2;
        if (py % PlankHeight && offset > 0 && offset <= PlankLength - width) {
            gfx.hline(px, py, width, grain & 2 ? GrainLight : GrainDark);
        }
    }
}
}

void Maze::start(uint32_t seed) {
    rng_ = seed ? seed : 1;
    level_ = 0;
    nextBoard();
}

unsigned Maze::random(unsigned limit) {
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return rng_ % limit;
}

int Maze::cellX(int i) const { return left_ + i % side_ * cellSize_ + cellSize_ / 2; }
int Maze::cellY(int i) const { return top_ + i / side_ * cellSize_ + cellSize_ / 2; }

int Maze::neighbours(int i, int (&out)[4]) const {
    const int col = i % side_, row = i / side_;
    int count = 0;
    if (col + 1 < side_ && cells_[i + 1] & Cell) out[count++] = i + 1;
    if (col > 0 && cells_[i - 1] & Cell) out[count++] = i - 1;
    if (row + 1 < side_ && cells_[i + side_] & Cell) out[count++] = i + side_;
    if (row > 0 && cells_[i - side_] & Cell) out[count++] = i - side_;
    return count;
}

bool Maze::open(int a, int b) const {
    if (b == a + 1) return cells_[a] & East;
    if (b == a - 1) return cells_[b] & East;
    if (b == a + side_) return cells_[a] & South;
    return cells_[b] & South;
}

int Maze::farthest(int from) const {
    bool seen[MaxCells]{};
    int queue[MaxCells]{from}, tail = 1;
    seen[from] = true;
    for (int head = 0; head < tail; ++head) {
        int next[4];
        const int n = neighbours(queue[head], next);
        for (int k = 0; k < n; ++k) {
            const int j = next[k];
            if (!seen[j] && open(queue[head], j)) {
                seen[j] = true;
                queue[tail++] = j;
            }
        }
    }
    return queue[tail - 1];
}

void Maze::nextBoard() {
    ++level_;
    side_ = level_ <= 2 ? 5 : 7;
    cellSize_ = side_ == 5 ? 62 : 46;
    radius_ = cellSize_ * 0.23f;
    left_ = CX - side_ * cellSize_ / 2;
    top_ = CY - side_ * cellSize_ / 2;
    const int count = side_ * side_;
    for (int i = 0; i < count; ++i) {
        const int dx = cellX(i) - CX, dy = cellY(i) - CY;
        cells_[i] = dx * dx + dy * dy <= 147 * 147 ? Cell : 0;
    }

    // Depth-first carve; mark every cell before it goes on the stack.
    const int center = count / 2;
    bool seen[MaxCells]{};
    int stack[MaxCells]{center}, depth = 1;
    seen[center] = true;
    while (depth) {
        const int i = stack[depth - 1];
        int next[4], fresh[4], choices = 0;
        const int n = neighbours(i, next);
        for (int k = 0; k < n; ++k) if (!seen[next[k]]) fresh[choices++] = next[k];
        if (!choices) {
            --depth;
            continue;
        }
        const int j = fresh[random(choices)];
        cells_[std::min(i, j)] |= std::abs(j - i) == 1 ? East : South;
        seen[j] = true;
        stack[depth++] = j;
    }
    start_ = farthest(center);
    finish_ = farthest(start_);

    // Only wrong turns can have holes; the route to the flag is always safe.
    wallCount_ = 0;
    auto wall = [this](int x0, int y0, int x1, int y1) {
        walls_[wallCount_++] = {int16_t(x0), int16_t(y0), int16_t(x1), int16_t(y1)};
    };
    for (int i = 0; i < count; ++i) {
        if (!(cells_[i] & Cell)) continue;
        int next[4], exits = 0;
        const int n = neighbours(i, next);
        for (int j = 0; j < n; ++j) exits += open(i, next[j]);
        if (exits == 1 && i != start_ && i != finish_ && (level_ > 1 || random(2) == 0)) {
            cells_[i] |= Hole;
        }

        const int c = i % side_, r = i / side_;
        const int x = left_ + c * cellSize_, y = top_ + r * cellSize_;
        const int right = x + cellSize_, bottom = y + cellSize_, half = 4;
        if (r == 0 || !(cells_[i - side_] & South)) wall(x - half, y - half, right + half, y + half);
        if (c == 0 || !(cells_[i - 1] & East)) wall(x - half, y - half, x + half, bottom + half);
        if (r + 1 == side_ || !(cells_[i + side_] & Cell)) wall(x - half, bottom - half, right + half, bottom + half);
        if (c + 1 == side_ || !(cells_[i + 1] & Cell)) wall(right - half, y - half, right + half, bottom + half);
    }

    boardDirty_ = true;
    boardStarted_ = false;
    resetBall();
}

void Maze::resetBall() {
    x_ = cellX(start_);
    y_ = cellY(start_);
    vx_ = vy_ = 0;
    phase_ = Phase::Rolling;
    phaseTime_ = 0;
}

void Maze::collide() {
    for (int i = 0; i < wallCount_; ++i) {
        const auto &w = walls_[i];
        const float px = std::clamp(x_, float(w.left), float(w.right));
        const float py = std::clamp(y_, float(w.top), float(w.bottom));
        const float dx = x_ - px, dy = y_ - py;
        const float distance2 = dx * dx + dy * dy;
        if (distance2 >= radius_ * radius_ || distance2 == 0) continue;
        // Substeps are shorter than the radius, so the center stays outside the rail.
        const float distance = std::sqrt(distance2), nx = dx / distance, ny = dy / distance;
        x_ = px + nx * radius_;
        y_ = py + ny * radius_;
        const float normalSpeed = vx_ * nx + vy_ * ny;
        if (normalSpeed < 0) {
            vx_ -= 1.28f * normalSpeed * nx;
            vy_ -= 1.28f * normalSpeed * ny;
        }
    }
}

uint16_t Maze::step(float xTilt, float yTilt, float seconds) {
    const float dt = std::clamp(seconds, 0.0f, 0.05f);
    phaseTime_ += dt;
    if (phase_ == Phase::Falling) {
        x_ += (holeX_ - x_) * dt * 12;
        y_ += (holeY_ - y_) * dt * 12;
        if (phaseTime_ >= 0.55f) resetBall();
        return NoClip;
    }
    if (phase_ == Phase::Cleared) {
        if (phaseTime_ >= 0.8f) nextBoard();
        return NoClip;
    }

    auto tilt = [](float g) { return std::abs(g) < 0.035f ? 0.0f : std::clamp(g, -1.0f, 1.0f); };
    const float friction = 1 - 1.35f * dt;
    vx_ = (vx_ + tilt(xTilt) * Gravity * dt) * friction;
    vy_ = (vy_ + tilt(yTilt) * Gravity * dt) * friction;
    const float speed = std::hypot(vx_, vy_);
    if (speed > MaxSpeed) {
        vx_ *= MaxSpeed / speed;
        vy_ *= MaxSpeed / speed;
    }
    const int steps = std::max(1, int(std::ceil(std::min(speed, MaxSpeed) * dt / (radius_ * 0.4f))));
    for (int step = 0; step < steps; ++step) {
        x_ += vx_ * dt / steps;
        y_ += vy_ * dt / steps;
        collide();
    }

    const int col = int(std::floor((x_ - left_) / cellSize_));
    const int row = int(std::floor((y_ - top_) / cellSize_));
    if (col < 0 || col >= side_ || row < 0 || row >= side_ || !(cells_[row * side_ + col] & Cell)) {
        resetBall();
        return NoClip;
    }
    const int i = row * side_ + col;
    if (!boardStarted_ && std::hypot(x_ - cellX(start_), y_ - cellY(start_)) >= radius_)
        boardStarted_ = true;
    if (!(cells_[i] & Hole) && i != finish_) return NoClip;
    const float dx = cellX(i) - x_, dy = cellY(i) - y_;
    const float trigger = cellSize_ * 0.25f;
    if (dx * dx + dy * dy >= trigger * trigger) return NoClip;
    holeX_ = cellX(i);
    holeY_ = cellY(i);
    phase_ = i == finish_ ? Phase::Cleared : Phase::Falling;
    phaseTime_ = 0;
    if (phase_ == Phase::Cleared && uint32_t(level_) > best_) {
        best_ = uint32_t(level_);
        boardDirty_ = true;
    }
    return phase_ == Phase::Cleared ? arcadeSuccessClip : marbleDropClip;
}

void Maze::drawBoard(wc::Gfx &gfx, bool timed) const {
    gfx.clear(Black);
    for (int i = 0; i < side_ * side_; ++i) {
        if (!(cells_[i] & Cell)) continue;
        const int x = cellX(i) - cellSize_ / 2, y = cellY(i) - cellSize_ / 2;
        drawFloor(gfx, x, y, cellSize_);
        if (cells_[i] & Hole) {
            const int r = cellSize_ * 3 / 10;
            gfx.fillCircle(cellX(i), cellY(i) + 2, r + 2, Gold);
            gfx.fillCircle(cellX(i), cellY(i), r + 1, Rail);
            gfx.fillCircle(cellX(i), cellY(i) + 2, r - 2, Ink);
        }
    }
    gfx.fillCircle(cellX(start_), cellY(start_), int(radius_) + 5, Green);
    gfx.fillCircle(cellX(start_), cellY(start_), int(radius_) + 1, Wood);

    const int flagX = cellX(finish_) - 10, flagY = cellY(finish_) - 14;
    gfx.fillRect(flagX - 2, flagY - 2, 27, 21, Ink);
    gfx.fillRect(flagX - 2, flagY, 3, 32, Ink);
    for (int r = 0; r < 3; ++r) for (int c = 0; c < 4; ++c) {
        gfx.fillRect(flagX + c * 6, flagY + r * 6, 6, 6, (r + c) % 2 ? Ink : Cream);
    }
    for (int i = 0; i < wallCount_; ++i) {
        const auto &w = walls_[i];
        gfx.fillRect(w.left, w.top, w.right - w.left, w.bottom - w.top, Rail);
        gfx.hline(w.left, w.top, w.right - w.left, RailLight);
        gfx.vline(w.left, w.top, w.bottom - w.top, RailLight);
    }
    char level[20], best[20];
    std::snprintf(level, sizeof(level), "LEVEL %d", level_);
    std::snprintf(best, sizeof(best), "BEST %u", unsigned(best_));
    gfx.textCentered(timed ? CX - 32 : CX, 38, level, Cream, 3, true);
    gfx.textCentered(CX, 420, best, rgb(216, 188, 146), 2, true);
}

void Maze::draw(wc::Gfx &gfx, std::optional<int> remainingSeconds) {
    if (boardDirty_) {
        drawBoard(gfx, remainingSeconds.has_value());
        boardDirty_ = marbleVisible_ = false;
        lastSeconds_ = -1;
    }
    if (remainingSeconds && lastSeconds_ != *remainingSeconds) {
        char timer[8];
        const unsigned seconds = unsigned(std::clamp(*remainingSeconds, 0, 60));
        std::snprintf(timer, sizeof(timer), "%u:%02u", seconds / 60, seconds % 60);
        gfx.fillRect(CX + 55, 31, 48, 14, Black);
        gfx.text(CX + 55, 31, timer, Gold, 2, true);
        lastSeconds_ = *remainingSeconds;
    }

    if (marbleVisible_) gfx.blit(underMarble_, Patch, Patch, patchX_, patchY_);
    const float scale = phase_ == Phase::Falling ? std::max(0.0f, 1 - phaseTime_ / 0.42f) : 1.0f;
    const int r = int(radius_ * scale), x = int(x_), y = int(y_);
    marbleVisible_ = r >= 2;
    if (!marbleVisible_) return;

    patchX_ = x - Patch / 2;
    patchY_ = y - Patch / 2;
    for (int row = 0; row < Patch; ++row) {
        std::copy_n(gfx.pixels() + (patchY_ + row) * wc::Gfx::W + patchX_, Patch,
                    underMarble_ + row * Patch);
    }
    gfx.fillCircle(x + 2, y + 3, r, Rail);
    gfx.fillCircle(x, y, r, rgb(51, 72, 81));
    gfx.fillCircle(x - 1, y - 1, r - 1, rgb(154, 183, 197));
    gfx.fillCircle(x - r / 4, y - r / 4, r * 2 / 3, rgb(201, 222, 226));
    gfx.fillCircle(x - r / 3, y - r / 3, r / 3, Cream);
    if (phase_ == Phase::Cleared) gfx.circle(x, y, r + 4, Gold);
}
}
