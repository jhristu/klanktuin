#pragma once
#include "engine/gfx.h"

namespace kt {
class GrandPrix {
public:
    void start(uint32_t seed);
    uint16_t tap();
    uint16_t step(float dt, float xTilt, float yTilt);
    void draw(wc::Gfx &gfx) const;
    bool moving() const;
    bool roundInProgress() const;

private:
    enum class Phase { Ready, Countdown, Racing, Finished };
    static constexpr int TrackSegments = 640, Laps = 3, Rivals = 5;
    struct Rival { float distance, lane, speed, targetLane, nextChange; };
    Phase phase_ = Phase::Ready;
    bool paused_ = false;
    uint32_t seed_ = 1;
    int track_ = 0;
    int8_t curves_[TrackSegments]{};
    Rival rivals_[Rivals]{};
    int lap_ = 1, place_ = Rivals + 1, lights_ = 3;
    float clock_ = 0, lapTime_ = 0, bestLap_ = 0;
    float distance_ = 0, speed_ = 0, lane_ = 0;
    float steer_ = 0, scenery_ = 0, bumpWait_ = 0, rebound_ = 0;
    float lapCueTime_ = 0;
    float skidWait_ = 0;
    float boost_ = 0, spin_ = 0;
    bool hardSteering_ = false;

    void newRace();
    float curve(int segment) const;
    void drawRoad(wc::Gfx &gfx) const;
};
}
