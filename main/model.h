#pragma once
#include "content.h"
#include <cstdint>

namespace kt {
// Fixed-capacity playback plans contain flash clip IDs and explicit silent gaps.
struct Segment { uint16_t clip = NoClip, gapMs = 0; };
struct Plan {
    Segment items[20]{};
    uint8_t count = 0;
    void clip(uint16_t id) { if (id != NoClip && count < 20) items[count++] = {id, 0}; }
    void gap(uint16_t ms) { if (count < 20) items[count++] = {NoClip, ms}; }
};
enum class Mode { Listen, Read, Build };
enum class Screen { Choose, Play, Win, Menu, Break, ArcadePicker, Arcade };

class Model {
public:
    Screen screen = Screen::Choose, beforeMenu = Screen::Choose;
    Mode mode = Mode::Listen;
    uint16_t word = 0, pictures[2]{};
    uint8_t target = 0, choices[2]{}, tray[8]{};
    bool used[8]{};
    uint8_t filled = 0, mistakes = 0;
    int lit = -1, wrong = -1;
    bool dirty = true, hint = false, muted = false;
    int64_t shakeUntil = 0, litUntil = 0;
    int64_t winStarted = 0;

    explicit Model(uint32_t seed = 1) : rng_(seed ? seed : 1) {}
    void start(Mode m, int64_t now);
    void choose();
    void menu();
    void trackMenuTap(bool footer, int64_t now);
    void resume(int64_t now);
    void cycleScreen(int64_t now);
    void setMuted(bool value, int64_t now);
    void previewSound(uint16_t clip);
    void replay();
    void answer(int index, int64_t now);
    void hearTile(int index, bool placed, int64_t now);
    static constexpr int64_t PracticeMs = 5 * 60 * 1000, BreakMs = 60 * 1000;
    void addPracticeTime(int64_t elapsed);
    int64_t breakRemaining(int64_t now) const;
    bool inArcade() const { return screen == Screen::Break || screen == Screen::Arcade; }
    void enterArcade();
    void leaveArcade(int64_t now);
    void tick(int64_t now, bool speaking);
    bool takePlan(Plan &out);
    const Word &current() const { return words[word]; }

private:
    uint32_t rng_;
    int lastWord_ = -1;
    int64_t nudgeAt_ = 0, winAfter_ = 0;
    int64_t practiceMs_ = 0, breakUntil_ = 0;
    int64_t firstMenuTap_ = 0;
    int menuTaps_ = 0;
    bool planPending_ = false;
    bool hasRound_ = false;
    Plan plan_;
    uint32_t random();
    void round(int64_t now);
    void continueRound(int64_t now);
    void beginPlan();
    void appendWord();
    void win(int64_t now, int finalSound = -1);
};
}
