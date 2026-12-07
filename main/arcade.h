#pragma once
#include "grand_prix.h"
#include "penalty.h"

namespace kt {
enum class ArcadeGame { Maze, Echo, Hoops, Flappy, GrandPrix, Penalty };
enum class FlightTheme { Day, Sunset, Night };

constexpr bool usesTilt(ArcadeGame game) {
    return game==ArcadeGame::Maze || game==ArcadeGame::GrandPrix || game==ArcadeGame::Penalty;
}

class Arcade {
public:
    void start(ArcadeGame game, uint32_t seed);
    void step(float dt, float xTilt=0, float yTilt=0, float zTilt=0);
    void tap(int x, int y);
    void press(int64_t nowMs);
    void release(int64_t nowMs);
    void draw(wc::Gfx &gfx, int64_t nowMs=0) const;
    uint16_t takeSound();
    uint16_t musicClip() const;
    bool roundInProgress() const;
    FlightTheme flightTheme() const { return bird_.theme; }
    uint8_t hoopsShooter() const { return hoops_.player; }
    bool dirty() const { return dirty_; }
    bool keepAwake() const { return game_==ArcadeGame::GrandPrix && grandPrix_.moving(); }
    void presented() { dirty_ = false; firstFrame_ = false; }

    static void drawPicker(wc::Gfx &gfx);
    static bool pick(int x, int y, ArcadeGame &game);
    static ArcadeGame randomGame(uint32_t random);

private:
    ArcadeGame game_ = ArcadeGame::Maze;
    uint32_t rng_ = 1;
    uint16_t sound_;
    bool dirty_ = true, firstFrame_ = true;
    unsigned random(unsigned limit);
    uint32_t randomValue();
    uint8_t randomPlayer();
    uint8_t nextPlayer();

    enum class EchoPhase { Ready, Show, Input, Good, Lost };
    struct {
        EchoPhase phase;
        uint8_t pattern[128];
        int length, index, lit, score;
        float time, lightTime;
    } echo_{};
    void echoRound();
    void echoStep(float dt);
    void echoTap(int x, int y);
    void drawEcho(wc::Gfx &gfx) const;

    enum class Shot { Aim, Charge, Air, Result };
    enum class ShotResult { Made, OffTarget, Short, Long };
    struct {
        Shot phase;
        int score;
        float x, time, direction;
        int64_t chargeStartedAt;
        ShotResult result;
        uint8_t player;
    } hoops_{};
    void hoopsStep(float dt);
    void drawHoops(wc::Gfx &gfx, int64_t nowMs) const;

    enum class Flight { Ready, Flying, Crashed };
    struct Gate { float x; int center; bool passed; };
    struct {
        Flight phase;
        FlightTheme theme;
        Gate gates[4];
        int score;
        float y, speed, time;
    } bird_{};
    void prepareFlight();
    void fly(float dt);
    void drawFlight(wc::Gfx &gfx) const;
    GrandPrix grandPrix_;
    Penalty penalty_;
};
}
