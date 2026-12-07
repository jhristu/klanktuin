#pragma once
#include "engine/gfx.h"

namespace kt {
class Penalty {
public:
    void start();
    uint16_t step(float dt, float xTilt, float yTilt, float zTilt);
    uint16_t tap();
    bool roundInProgress() const { return phase_ != Phase::Aim; }
    void draw(wc::Gfx &gfx, bool firstFrame) const;
    static void drawBall(wc::Gfx &gfx, int x, int y, int radius);

private:
    enum class Phase { Aim, Kick, Result };
    enum class Outcome { Goal, Saved, Short };
    Phase phase_ = Phase::Aim;
    Outcome outcome_ = Outcome::Short;
    unsigned goals_ = 0;
    float time_ = 0, powerCycle_ = 0, flightTime_ = 0;
    float aimX_ = 0, aimY_ = 0, targetX_ = 0, targetY_ = 0;
    float keeperX_ = 0, keeperDir_ = 1, diveX_ = 0, diveY_ = 0;
    float levelX_ = 0, levelPitch_ = 0, tiltX_ = 0, tiltPitch_ = 0;
    bool calibrated_ = false;

    void aim(float dt, float xTilt, float yTilt, float zTilt);
    bool covered() const;
    float power() const;
};
}
