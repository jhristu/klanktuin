// Road projection, race structure and car artwork adapted from
// PartiallyFrozen/tilt-a-tron (games/racer/racer.c and tools/make_sprites.py).
// Distributed under LICENSE.upstream.
#include "grand_prix.h"
#include "content.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

namespace kt {
namespace {
using wc::Gfx;
using wc::rgb;
using wc::Color;
constexpr int CX = Gfx::CX, Horizon = 190;
constexpr float Segment = 200, RoadHalf = 2200, CameraHeight = 1000, Depth = 0.84f;
constexpr float PlayerZ = CameraHeight * Depth;
constexpr float MaxSpeed = 8800;
constexpr int DrawDistance = 84;
constexpr auto Ink = rgb(15, 23, 36), White = rgb(250, 248, 229);
constexpr auto Gold = rgb(255, 219, 115), Mint = rgb(135, 250, 176), Red = rgb(255, 95, 78);
constexpr auto Grass = rgb(34, 113, 62), LightGrass = rgb(39, 124, 66);
constexpr auto Sand = rgb(184, 116, 68), LightSand = rgb(196, 128, 74);
constexpr auto Scree = rgb(85, 110, 111), LightScree = rgb(94, 122, 120);
constexpr Color Bodies[] = {rgb(53, 134, 249), rgb(252, 193, 47), rgb(73, 198, 104),
                            rgb(186, 98, 232), rgb(248, 133, 52), rgb(233, 48, 47)};
constexpr Color Shades[] = {rgb(29, 73, 155), rgb(152, 100, 26), rgb(28, 115, 59),
                            rgb(111, 54, 153), rgb(160, 74, 30), rgb(140, 25, 30)};

uint32_t nextRandom(uint32_t &seed) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}

// Narrow the frame's contact window to the time spent overlapping on one axis.
bool overlap(float offset, float velocity, float reach, float &enter, float &leave) {
    if (velocity == 0) return std::abs(offset) < reach;
    const float t0 = (-reach - offset) / velocity;
    const float t1 = (reach - offset) / velocity;
    enter = std::max(enter, std::min(t0, t1));
    leave = std::min(leave, std::max(t0, t1));
    return enter < leave;
}

void span(Gfx &g, int y, float from, float to, Color color) {
    const int left = int(std::lround(from)), right = int(std::lround(to));
    if (left < right) g.hline(left, y, right - left, color);
}

void car(Gfx &g, float x, float bottom, float width, int livery, float lean) {
    constexpr char Sprite[][33] = {
        "...WWWWWWWWWWWWWWWWWWWWWWWWWW...",
        "...WNNNNNNNNNNNNNNNNNNNNNNNNW...",
        "...WNBBBBBBBBBBBBBBBBBBBBBBNW...",
        "...WWWWWWWWWWWWWWWWWWWWWWWWWW...",
        "...W...........HHH..........W...",
        "...W..........HhhhH.........W...",
        "TTTTTT........BHHHB.......TTTTTT",
        "TtTTTTT......BBBBBBB.....TTTTTtT",
        "TtTTTTTGGG.BBBBbbBBBB.GGGTTTTTtT",
        "TtTTTTTGGBBBBbbbbbbBBBBGGTTTTTtT",
        "TtTTTTT.BBBBbbKKKKbbBBBB.TTTTTtT",
        "TtTTTTT.BBBbbKRRRRKbbBBB.TTTTTtT",
        "TtTTTTT..GGGGKKKKKKGGGG..TTTTTtT",
        "TtTTTTT...GGGGGGGGGGG...TTTTTtT.",
        "TTTTTT.....GGG....GGG.....TTTTTT",
        ".TTTT......................TTTT.",
    };
    if (width < 5) {
        g.fillRect(int(x) - 1, int(bottom) - 2, 3, 2, Bodies[livery]);
        return;
    }
    const float unit = width / 32.0f;
    if (x + width < 0 || x - width >= Gfx::W || bottom - 16 * unit >= Gfx::H) return;
    for (int row = 0; row < 16; ++row) {
        const int y = int(bottom - (16 - row) * unit);
        const int height = int(bottom - (15 - row) * unit) - y;
        if (!height) continue;
        for (int col = 0; col < 32;) {
            const int start = col;
            const char pixel = Sprite[row][col++];
            while (col < 32 && Sprite[row][col] == pixel) ++col;
            Color color;
            switch (pixel) {
            case 'B': color = Bodies[livery]; break;
            case 'b': color = Shades[livery]; break;
            case 'W': color = Ink; break;
            case 'N': case 'h': color = White; break;
            case 'H': color = Gold; break;
            case 'T': color = rgb(18, 19, 23); break;
            case 't': color = rgb(66, 68, 75); break;
            case 'G': color = rgb(118, 124, 135); break;
            case 'K': color = wc::colors::black; break;
            case 'R': color = Red; break;
            default: continue;
            }
            const float shift = pixel == 'T' || pixel == 't' ? 0 : lean * (16 - row) * unit * 0.1f;
            const int left = int(x + shift + (start - 16) * unit);
            const int right = int(x + shift + (col - 16) * unit);
            g.fillRect(left, y, right - left, height, color);
        }
    }
}

void sky(Gfx &g, const Color (&bands)[6], Color ground) {
    for (int band = 0; band < 6; ++band) {
        const int y = band * Horizon / 6;
        g.fillRect(0, y, Gfx::W, (band + 1) * Horizon / 6 - y, bands[band]);
    }
    g.fillRect(0, Horizon, Gfx::W, Gfx::H - Horizon, ground);
}

void forest(Gfx &g, float scenery) {
    constexpr Color Sky[] = {rgb(26, 64, 144), rgb(35, 83, 163), rgb(53, 106, 183),
                             rgb(81, 135, 201), rgb(116, 163, 216), rgb(159, 192, 230)};
    sky(g, Sky, Grass);
    const int sun = 331 - int(scenery * 0.27f) % 93;
    g.fillCircle(sun, 110, 30, rgb(236, 199, 110));
    g.fillCircle(sun, 110, 25, rgb(255, 232, 157));
    for (int i = 0; i < 4; ++i) {
        const int x = (int(560 + i * 143 - scenery * 0.4f) % 560 + 560) % 560 - 42;
        const int y = 81 + i % 3 * 18;
        g.fillRect(x, y, 56, 4, White);
        g.fillRect(x + 13, y - 4, 28, 5, White);
        g.fillRect(x + 20, y - 7, 12, 4, White);
    }
    for (int x = 0; x < Gfx::W; x += 3) {
        const float far = x + scenery * 0.52f, near = x + scenery;
        const int ridge = 32 + int(13 * std::sin(far * 0.024f) + 10 * std::sin(far * 0.048f));
        const int foothill = 15 + int(8 * std::sin(near * 0.037f + 2));
        g.fillRect(x, Horizon - ridge, 3, ridge, rgb(90, 118, 160));
        g.fillRect(x, Horizon - foothill, 3, foothill, rgb(47, 74, 106));
    }
}

void desert(Gfx &g, float scenery) {
    constexpr Color Sky[] = {rgb(92, 48, 101), rgb(129, 60, 106), rgb(167, 76, 107),
                             rgb(203, 100, 103), rgb(233, 137, 108), rgb(249, 176, 120)};
    sky(g, Sky, Sand);
    const int sun = 324 - int(scenery * 0.19f) % 80;
    g.fillCircle(sun, 132, 32, rgb(255, 195, 115));
    g.fillCircle(sun, 132, 27, rgb(255, 224, 153));
    for (int x = 0; x < Gfx::W; x += 2) {
        const int far = x + int(scenery * 0.42f);
        const int near = x + int(scenery * 0.78f);
        const int ridge = 12 + std::clamp(110 - std::abs((far % 264 + 264) % 264 - 132), 0, 38);
        const int mesa = std::clamp(101 - std::abs((near % 296 + 296) % 296 - 78) * 2, 0, 34);
        g.fillRect(x, Horizon - ridge, 2, ridge, rgb(164, 83, 88));
        if (mesa > 0) {
            g.fillRect(x, Horizon - mesa, 2, mesa, rgb(128, 63, 66));
            if (mesa > 12) g.fillRect(x, Horizon - mesa + 7, 2, 3, rgb(203, 111, 81));
        }
    }
}

void mountains(Gfx &g, float scenery) {
    constexpr Color Sky[] = {rgb(34, 56, 109), rgb(47, 76, 129), rgb(62, 101, 151),
                             rgb(88, 132, 173), rgb(120, 166, 192), rgb(156, 196, 209)};
    sky(g, Sky, Scree);
    for (int x = 0; x < Gfx::W; x += 2) {
        const int far = x + int(scenery * 0.36f);
        const int near = x + int(scenery * 0.68f);
        const int face = (far % 216 + 216) % 216 - 96;
        const int peak = std::max(0, 106 - (face < 0 ? -face * 5 / 4 : face));
        const int snowline = 63 + (std::abs(face) % 14) / 2;
        const int ridge = 14 + std::max(0, 42 - std::abs((near % 148 + 148) % 148 - 74));
        g.fillRect(x, Horizon - peak, 2, peak, face < 0 ? rgb(110, 142, 167) : rgb(76, 99, 138));
        if (peak > snowline)
            g.fillRect(x, Horizon - peak, 2, peak - snowline, face < 0 ? White : rgb(178, 204, 219));
        g.fillRect(x, Horizon - ridge, 2, ridge, rgb(57, 79, 105));
    }
}

void tree(Gfx &g, int x, int bottom, int h) {
    if (h < 4) return;
    g.fillRect(x - h / 14, bottom - h / 4, std::max(1, h / 7), h / 4, rgb(97, 63, 38));
    for (int tier = 2; tier >= 0; --tier) {
        const int top = bottom - h + tier * h / 5;
        for (int row = 0; row < h / 2; ++row) {
            const int half = row * (4 + tier) / 10;
            g.hline(x - half, top + row, half * 2 + 1, rgb(21, 86, 47));
            g.hline(x - half, top + row, half + 1, rgb(70, 153, 77));
        }
    }
}

void cactus(Gfx &g, int x, int bottom, int h) {
    if (h < 4) return;
    constexpr auto Shade = rgb(43, 82, 57), Light = rgb(102, 143, 74);
    const int stem = std::max(1, h / 6), arm = std::max(1, h / 8);
    g.fillRect(x - h / 3, bottom - h * 2 / 3, arm, h / 3, Shade);
    g.fillRect(x - h / 3, bottom - h / 3, h / 3, arm, Shade);
    g.fillRect(x + h / 4, bottom - h * 4 / 5, arm, h / 3, Shade);
    g.fillRect(x, bottom - h * 4 / 5 + h / 3, h / 4 + arm, arm, Shade);
    g.fillRect(x - stem / 2, bottom - h, stem, h, Light);
    g.fillRect(x - stem / 2 + stem / 2, bottom - h + 1, stem - stem / 2, h - 1, Shade);
}

void boulder(Gfx &g, int x, int bottom, int h) {
    if (h < 4) return;
    h /= 2;
    for (int row = 0; row < h; ++row) {
        const int left = x - h / 3 - row / 2, right = x + h / 3 + row;
        const int edge = x + row / 3;
        g.hline(left, bottom - h + row, edge - left, rgb(151, 174, 178));
        g.hline(edge, bottom - h + row, right - edge, rgb(63, 79, 94));
    }
}

struct Bend { int length, strength; };
struct Track {
    Color ground, alternatingGround;
    void (*landscape)(Gfx &, float);
    void (*roadside)(Gfx &, int, int, int);
    Bend bends[10];
};
constexpr Track Tracks[] = {
    {Grass, LightGrass, forest, tree, {}},
    {Sand, LightSand, desert, cactus,
     {{100, 16}, {76, -21}, {96, 17}, {88, 0}, {105, -23}, {75, 18}}},
    {Scree, LightScree, mountains, boulder,
     {{48, -28}, {52, 30}, {50, -26}, {54, 25}, {62, 17}, {47, -30}, {50, 29}, {59, -21},
      {60, 0}, {58, 25}}},
};

void gantry(Gfx &g, int x, int bottom, int halfRoad, bool go) {
    const int height = halfRoad, width = halfRoad * 7 / 3;
    const int post = std::max(2, height / 15), beam = std::max(3, height / 9);
    const int left = x - width / 2, top = bottom - height;
    g.fillRect(left, top, post, height, Ink);
    g.fillRect(left + width - post, top, post, height, Ink);
    g.fillRect(left, top, width, beam, Ink);
    const int tile = std::max(2, beam / 2);
    for (int col = 0; col * tile < width; ++col) {
        for (int row = 0; row < 2; ++row) {
            if ((col + row) % 2 == 0)
                g.fillRect(left + col * tile, top + row * tile,
                           std::min(tile, width - col * tile), tile, White);
        }
    }
    g.fillRect(x - 4 * tile, top + beam, 8 * tile, 2 * tile, Ink);
    for (int light : {-2, 0, 2})
        g.fillRect(x + light * tile - tile / 2, top + beam + tile / 2, tile, tile, go ? Mint : Red);
}
}

void GrandPrix::start(uint32_t seed) {
    seed_ = seed ? seed : 1;
    newRace();
}

void GrandPrix::newRace() {
    track_ = nextRandom(seed_) % std::size(Tracks);
    // Keep the grid and the run-in straight; ease both ends of each bend.
    std::fill_n(curves_, TrackSegments, 0);
    int start = 60;
    const auto addBend = [&](int length, int strength) {
        for (int i = 0; i < length; ++i) {
            const float ease = std::clamp(std::min(i, length - 1 - i) / 15.0f, 0.0f, 1.0f);
            curves_[start + i] = int8_t(std::lround(strength * ease * ease * (3 - 2 * ease)));
        }
        start += length;
    };
    if (track_ == 0) {
        int side = nextRandom(seed_) & 1 ? 1 : -1;
        for (int section = 0; section < 10; ++section) {
            addBend(54, side * (17 + int(nextRandom(seed_) % 13)));
            if (nextRandom(seed_) % 4 != 0) side = -side;
        }
    } else {
        const int direction = nextRandom(seed_) & 1 ? 1 : -1;
        for (const auto &bend : Tracks[track_].bends)
            addBend(bend.length, direction * bend.strength);
    }
    for (int i = 0; i < Rivals; ++i)
        rivals_[i] = {(i + 1) * 950.0f, i % 2 ? 0.49f : -0.49f, MaxSpeed * (0.72f + i * 0.06f)};
    phase_ = Phase::Ready;
    paused_ = false;
    lap_ = 1;
    place_ = Rivals + 1;
    lights_ = 3;
    clock_ = lapTime_ = bestLap_ = distance_ = speed_ = lane_ = steer_ = scenery_ = bumpWait_ = 0;
    lapCueTime_ = 0;
}

float GrandPrix::curve(int segment) const {
    return curves_[segment % TrackSegments] * 0.1f;
}

bool GrandPrix::moving() const {
    return !paused_ && roundInProgress();
}

bool GrandPrix::roundInProgress() const {
    return phase_ == Phase::Countdown || phase_ == Phase::Racing;
}

uint16_t GrandPrix::tap() {
    switch (phase_) {
    case Phase::Ready:
        phase_ = Phase::Countdown;
        clock_ = 0;
        return beepClip;
    case Phase::Countdown:
    case Phase::Racing:
        paused_ = !paused_;
        steer_ = 0;
        break;
    case Phase::Finished:
        newRace();
        break;
    }
    return NoClip;
}

uint16_t GrandPrix::step(float dt, float xTilt, float yTilt) {
    dt = std::clamp(dt, 0.0f, 0.05f);
    if (!moving() || dt == 0) return NoClip;
    clock_ += dt;
    if (phase_ == Phase::Countdown) {
        if (clock_ < 1) return NoClip;
        clock_ -= 1;
        if (--lights_ > 0) return beepClip;
        phase_ = Phase::Racing;
        return raceGoClip;
    }

    // Use wheel angle upright and side-to-side tilt when held nearly flat.
    constexpr float FullLock = 0.60f, DeadZone = 0.05f;
    const float angle = yTilt >= 0.3f ? std::atan2(xTilt, yTilt) : xTilt / 0.4f;
    const float input = std::copysign(std::clamp((std::abs(angle) - DeadZone) / FullLock, 0.0f, 1.0f), angle);
    steer_ += (input - steer_) * (dt / (0.12f + dt));

    const float bend = curve(int(distance_ / Segment));
    const float pace = speed_ / MaxSpeed;
    const float centering = 0.20f * lane_ * (1 - std::abs(steer_));
    const float drift = bend * pace * 0.265f;
    const float previousLane = lane_;
    lane_ = std::clamp(lane_ + (steer_ * 1.65f - drift - centering) * pace * dt, -1.32f, 1.32f);
    // The outside tyres reach the kerb before the middle of the car does.
    constexpr float RunoffStart = 0.84f;
    const float runoff = std::clamp((std::abs(lane_) - RunoffStart) / 0.30f, 0.0f, 1.0f);
    const float target = MaxSpeed * (1 - 0.23f * runoff);
    speed_ += std::clamp(target - speed_, -2700 * dt, 4300 * dt);
    scenery_ += bend * pace * dt * 30;

    constexpr float TrackLength = TrackSegments * Segment, Finish = Laps * TrackLength;
    bumpWait_ = std::max(0.0f, bumpWait_ - dt);
    lapCueTime_ = std::max(0.0f, lapCueTime_ - dt);
    uint16_t sound = NoClip;
    if (bumpWait_ == 0) {
        const float lateralSpeed = (lane_ - previousLane) / dt;
        const float frameEnd = std::min(dt, (Finish - distance_) / speed_);
        for (const auto &rival : rivals_) {
            if (rival.distance >= Finish) continue;
            float enter = 0, leave = std::min(frameEnd, (Finish - rival.distance) / rival.speed);
            const float side = previousLane - rival.lane;
            if (!overlap(rival.distance - distance_, rival.speed - speed_, 190, enter, leave) ||
                !overlap(side, lateralSpeed, 0.26f, enter, leave)) continue;

            const float contactSide = side + lateralSpeed * enter;
            const float direction = contactSide == 0 ? -rival.lane : contactSide;
            lane_ = std::clamp(rival.lane + std::copysign(0.32f, direction), -RunoffStart, RunoffStart);
            speed_ *= 0.62f;
            bumpWait_ = 0.8f;
            // Effects replace the current one-shot, so keep bumps from cutting off a lap cue.
            if (lapCueTime_ == 0) sound = beepClip;
            break;
        }
    }

    // Rank at the instant we reach the finish, including rivals that already finished.
    const float timeToFinish = (Finish - distance_) / speed_;
    const bool finished = timeToFinish <= dt;
    const float elapsed = std::min(dt, timeToFinish);
    distance_ = finished ? Finish : distance_ + speed_ * elapsed;
    lapTime_ += elapsed;
    place_ = 1;
    for (auto &rival : rivals_) {
        rival.distance += rival.speed * elapsed;
        if (rival.distance > distance_) ++place_;
    }
    if (finished || (lap_ < Laps && distance_ >= lap_ * TrackLength)) {
        const float carry = (distance_ - lap_ * TrackLength) / speed_;
        const float completedLap = lapTime_ - carry;
        bestLap_ = bestLap_ == 0 ? completedLap : std::min(bestLap_, completedLap);
        lapTime_ = carry;
        if (finished) {
            phase_ = Phase::Finished;
            speed_ = 0;
            return raceFinishClip;
        }
        ++lap_;
        const uint16_t cue = lap_ == Laps ? raceFinalLapClip : raceLapClip;
        const auto &clip = clips[cue]; // Lap cues are stored as 16-bit mono PCM.
        lapCueTime_ = float(clip.bytes) / (2 * clip.rate);
        return cue;
    }
    return sound;
}

void GrandPrix::drawRoad(Gfx &g) const {
    const auto &track = Tracks[track_];
    struct Slice { float z, center; };
    Slice slices[DrawDistance + 1];
    constexpr float TrackLength = TrackSegments * Segment;
    // distance_ follows the car; project from a camera one car-length behind it.
    const float camera = distance_ + TrackLength - PlayerZ;
    const int base = int(camera / Segment);
    const float fraction = (camera - base * Segment) / Segment;
    float center = 0, turn = -curve(base) * fraction;
    for (int i = 0; i <= DrawDistance; ++i) {
        slices[i] = {(i - fraction) * Segment, center};
        center += turn;
        turn += curve(base + i);
    }

    // Invert the projection once per scanline; each row maps to a single road slice.
    for (int y = Horizon + 1; y < Gfx::H; ++y) {
        const float scale = (y - Horizon) / CameraHeight;
        const float z = Depth * CX / scale;
        const float index = z / Segment + fraction;
        if (index >= DrawDistance) continue;
        const int i = int(index), segment = (base + i) % TrackSegments;
        const float worldX = slices[i].center + (slices[i + 1].center - slices[i].center) * (index - i);
        const float x = CX + (worldX - lane_ * RoadHalf) * scale, w = RoadHalf * scale;
        const bool stripe = (segment / 3) % 2;
        g.hline(0, y, Gfx::W, stripe ? track.alternatingGround : track.ground);
        span(g, y, x - w * 1.09f, x + w * 1.09f, stripe ? Bodies[Rivals] : White);
        span(g, y, x - w, x + w, stripe ? rgb(85, 88, 98) : rgb(76, 80, 90));
        if (segment == 0) {
            for (int tile = 0; tile < 12; ++tile) {
                if ((tile + (index - i >= 0.5f)) % 2 == 0)
                    span(g, y, x - w + tile * w / 6, x - w + (tile + 1) * w / 6, White);
            }
        } else if (stripe) {
            for (float line : {-1.0f / 3, 1.0f / 3})
                span(g, y, x + w * (line - 0.015f), x + w * (line + 0.015f), White);
        }
    }

    // Scenery and rivals are drawn back to front; no scene buffer or textures needed.
    for (int i = DrawDistance - 1; i >= 1; --i) {
        const auto &slice = slices[i];
        if (slice.z < 300) break;
        const int segment = (base + i) % TrackSegments;
        const float scale = Depth * CX / slice.z;
        const float x = CX + (slice.center - lane_ * RoadHalf) * scale;
        const int bottom = Horizon + int(CameraHeight * scale);
        if (segment == 14) gantry(g, int(x), bottom, int(RoadHalf * scale), phase_ == Phase::Racing);
        if (segment % 7 == 3 && segment > 18) {
            const int side = (segment / 7) % 2 ? 1 : -1;
            track.roadside(g, int(x + side * RoadHalf * 1.48f * scale), bottom, int(1450 * scale));
            if (segment % 3 == 0)
                track.roadside(g, int(x - side * RoadHalf * 1.66f * scale), bottom, int(1100 * scale));
        }
        // Several cars can share a slice. Order them by exact distance for occlusion.
        int order[Rivals], count = 0;
        for (int r = 0; r < Rivals; ++r) {
            const float z = rivals_[r].distance - distance_ + PlayerZ;
            if (z < slice.z || z >= slices[i + 1].z) continue;
            int slot = count++;
            while (slot > 0 && rivals_[order[slot - 1]].distance < rivals_[r].distance) {
                order[slot] = order[slot - 1];
                --slot;
            }
            order[slot] = r;
        }
        for (int slot = 0; slot < count; ++slot) {
            const int r = order[slot];
            const auto &rival = rivals_[r];
            const float z = rival.distance - distance_ + PlayerZ;
            if (z < PlayerZ - 180) continue;
            const float t = (z - slice.z) / Segment;
            const float worldX = slice.center + (slices[i + 1].center - slice.center) * t;
            const float zoom = Depth * CX / z;
            car(g, CX + (worldX + (rival.lane - lane_) * RoadHalf) * zoom,
                Horizon + CameraHeight * zoom, 620 * zoom, r, 0);
        }
    }
}

void GrandPrix::draw(Gfx &g) const {
    Tracks[track_].landscape(g, scenery_);
    drawRoad(g);
    car(g, CX + steer_ * 10, Horizon + CX, 142, Rivals, steer_);
    if (phase_ == Phase::Racing && !paused_) {
        const int wheel = CX + int(steer_ * 43);
        g.fillRect(CX - 49, 437, 98, 7, Ink);
        g.vline(CX, 435, 11, White);
        g.fillCircle(wheel, 440, 5, Mint);
    }

    char text[32];
    g.textCentered(CX, 37, "GRAND PRIX", White, 3, true);
    g.fillRect(114, 59, 238, 35, Ink);
    std::snprintf(text, sizeof(text), "P%d", place_);
    g.textCentered(142, 77, text, Gold, 2, true);
    std::snprintf(text, sizeof(text), "%d KM/U", int(speed_ * 225 / MaxSpeed));
    g.textCentered(CX, 77, text, White, 2, true);
    std::snprintf(text, sizeof(text), "%d/%d", lap_, Laps);
    g.textCentered(322, 77, text, White, 2, true);

    if (paused_) {
        g.fillRect(CX - 106, 224, 212, 48, Ink);
        g.textCentered(CX, 248, "GEPAUZEERD", White, 3, true);
    } else if (phase_ == Phase::Ready) {
        constexpr int PlayY = 248;
        g.fillCircle(CX, PlayY, 31, Ink);
        for (int dy = -14; dy <= 14; ++dy)
            g.hline(CX - 8, PlayY + dy, 25 - 24 * std::abs(dy) / 14, Mint);
    } else if (phase_ == Phase::Countdown || (phase_ == Phase::Racing && clock_ < 0.65f)) {
        const bool go = phase_ == Phase::Racing;
        g.fillRect(161, 206, 144, 84, Ink);
        std::snprintf(text, sizeof(text), "%d", lights_);
        g.textCentered(CX, 248, go ? "GO!" : text, go ? Mint : Red, 7, true);
    } else if (phase_ == Phase::Finished) {
        g.fillRect(61, 207, 344, 82, Ink);
        std::snprintf(text, sizeof(text), "FINISH! P%d", place_);
        g.textCentered(CX, 233, text, place_ == 1 ? Mint : White, 4, true);
        std::snprintf(text, sizeof(text), "BESTE RONDE %.1f S", double(bestLap_));
        g.textCentered(CX, 267, text, Gold, 2, true);
    }
}
}
