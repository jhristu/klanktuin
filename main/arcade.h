#pragma once
#include "grand_prix.h"
#include <optional>

namespace kt {
enum class ArcadeGame { Maze, Echo, Hoops, Flappy, GrandPrix, Horse };
constexpr bool jumpsOnPress(ArcadeGame game) {
    return game==ArcadeGame::Flappy || game==ArcadeGame::Horse;
}
enum class FlightTheme { Day, Sunset, Night };
enum class HorseWeather { Day, Rain, Sunset };

constexpr bool usesTilt(ArcadeGame game) {
    return game==ArcadeGame::Maze || game==ArcadeGame::GrandPrix;
}

class Arcade {
public:
    void start(ArcadeGame game, uint32_t seed);
    void step(float dt, float xTilt=0, float yTilt=0);
    void tap(int x, int y);
    void press(int64_t nowMs);
    void release(int64_t nowMs);
    void pressEchoPad(int x, int y);
    void releaseEchoPad(int x, int y, bool activate);
    void draw(wc::Gfx &gfx, int64_t nowMs=0) const;
    uint16_t takeSound();
    uint16_t musicClip() const;
    bool roundInProgress() const;
    FlightTheme flightTheme() const { return bird_.theme; }
    uint8_t hoopsShooter() const { return hoops_.player; }
    int horseClears() const { return horse_.score; }
    int horseStars() const { return horse_.stars; }
    int horseCoat() const { return horse_.coat; }
    HorseWeather horseWeather() const { return horse_.weather; }
    bool dirty() const { return dirty_; }
    bool keepAwake() const { return game_==ArcadeGame::GrandPrix && grandPrix_.moving(); }
    void presented();

    static void drawPicker(wc::Gfx &gfx, std::optional<ArcadeGame> pressed = {});
    static bool pick(int x, int y, ArcadeGame &game);
    ArcadeGame nextBreakGame();

private:
    ArcadeGame game_ = ArcadeGame::Maze;
    unsigned breakIndex_ = 0;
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
    EchoPhase echoPhaseAtPress_ = EchoPhase::Ready;
    int echoPressedPad_ = -1;
    float echoPressTime_ = 0;
    bool echoPadHeld_ = false, echoPressPresented_ = false;
    void echoRound();
    void echoStep(float dt);
    void echoTap(int x, int y);
    void drawEcho(wc::Gfx &gfx) const;

    enum class Shot { Aim, Charge, Air, Result };
    enum class ShotResult { Made, OffTarget, Short, Long, Airball };
    struct {
        Shot phase;
        int score;
        float x, time, direction;
        int64_t chargeStartedAt;
        int releasedPowerMs;
        ShotResult result;
        uint8_t player;
        uint8_t airballsSinceChant=0;
    } hoops_{};
    int hoopsChargeMs(int64_t nowMs) const;
    ShotResult hoopsResult(int powerMs) const;
    void hoopsStep(float dt);
    void drawHoops(wc::Gfx &gfx, int64_t nowMs) const;

    enum class Flight { Ready, Flying, Crashed };
    struct Gate { float x; int center, number; bool passed; };
    struct {
        Flight phase;
        FlightTheme theme;
        Gate gates[4];
        int score, seedGate, turboPipes;
        float y, speed, time, scroll, flapTime;
        float seedTime, turboTime;
    } bird_{};
    int nextFlightTheme_ = -1;
    void prepareFlight();
    void fly(float dt);
    void drawFlight(wc::Gfx &gfx) const;
    struct {
        float fence=464, previous=-50, distance=0, jump=0, resultTime=0;
        float landing=0, stride=0;
        float celebration=0, rainTime=0;
        int score=0, stars=0, coat=0;
        HorseWeather weather=HorseWeather::Day;
        bool stopped=false, perfect=false;
    } horse_;
    std::optional<HorseWeather> nextHorseWeather_;
    void prepareRide();
    void horseStep(float dt);
    void horseTap();
    void drawHorse(wc::Gfx &gfx) const;
    GrandPrix grandPrix_;
};
}
