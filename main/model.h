#pragma once
#include "content.h"
#include <cstdint>
#include <vector>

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
constexpr int ListenChoiceCount = 4;
constexpr int ReadChoiceCount = 4;
enum class Screen { Choose, Play, Win, Menu, Timing, BreakIntro, Break, ArcadePicker, Arcade };
enum class Duration : uint8_t { Short, Medium, Long, Count };
constexpr int durationSeconds(Duration duration) {
    constexpr int seconds[] = {30, 120, 300};
    return seconds[int(duration)];
}
struct SessionTiming {
    Duration practice = Duration::Long;
    Duration arcadeBreak = Duration::Medium;
};
enum class TapControl { None, Replay, Answer, WordTile, Dial };
struct TapAnimation {
    static constexpr int64_t DurationMs = 165;
    TapControl control = TapControl::None;
    int index = 0;
    int64_t started = 0, releasedAt = -1;   // -1 while a finger still holds it down
};

class Model {
public:
    Screen screen = Screen::Choose, beforeMenu = Screen::Choose;
    SessionTiming timing;
    Mode mode = Mode::Listen;
    uint16_t word = 0, pictures[ReadChoiceCount]{};
    uint8_t target = 0, choices[ListenChoiceCount]{}, tray[8]{};
    bool used[8]{};
    uint8_t filled = 0, mistakes = 0;
    int lit = -1, wrong = -1;
    bool dirty = true, hint = false, muted = false;
    int64_t shakeUntil = 0, litUntil = 0;
    int64_t winStarted = 0;

    explicit Model(uint32_t seed = 1);
    void start(Mode m, int64_t now);
    void choose();
    void menu();
    void openTiming();
    void trackMenuTap(bool footer, int64_t now);
    void resume(int64_t now);
    void cycleScreen(int64_t now);
    void setMuted(bool value, int64_t now);
    void previewSound(uint16_t clip);
    void pressTap(TapControl control, int index, int64_t now);
    void releaseTap(int64_t now);
    void tapReplay(int64_t now);
    void answer(int index, int64_t now);
    void hearTile(int index, bool placed, int64_t now);
    const TapAnimation &tapAnimation() const { return tap_; }
    void addPracticeTime(int64_t elapsed);
    int64_t breakRemaining(int64_t now) const;
    bool inArcade() const { return screen == Screen::BreakIntro || screen == Screen::Break || screen == Screen::Arcade; }
    void beginBreak(int64_t now);
    void enterArcade();
    void leaveArcade(int64_t now);
    void tick(int64_t now, bool speaking);
    bool takePlan(Plan &out);
    const Word &current() const { return words[word]; }
    bool matchesNextTile(int index) const;
    std::vector<uint8_t> reviewData(Mode m) const;
    void restoreReview(Mode m, const std::vector<uint8_t> &data);
    bool reviewDirty(Mode m) const { return review_[int(m)].dirty; }
    void markReviewSaved(Mode m) { review_[int(m)].dirty = false; }

private:
    struct ReviewItem {
        uint8_t stage = 0;  // 0: ordinary play, 1: short review, 2: longer review
        uint8_t wait = 0;   // other answered rounds before review is due
    };
    struct ModeReview {
        std::vector<ReviewItem> items;
        uint8_t gap = 0;   // ordinary answered rounds before another review
        bool dirty = false;
    };
    ModeReview review_[3];
    bool reviewRound_ = false, roundJudged_ = false, roundAssisted_ = false;
    uint32_t rng_;
    int lastWord_ = -1, lastSound_ = -1;
    int64_t nudgeAt_ = 0, winAfter_ = 0;
    int64_t practiceMs_ = 0, breakUntil_ = 0;
    int64_t firstMenuTap_ = 0;
    int menuTaps_ = 0;
    bool planPending_ = false;
    bool hasRound_ = false;
    Plan plan_;
    TapAnimation tap_;
    uint32_t random();
    int pickTarget(int previous);
    void judgeRound(bool missed);
    void round(int64_t now);
    void continueRound(int64_t now);
    void beginPlan();
    void appendWord();
    void replay();
    void animateTap(TapControl control, int index, int64_t now);
    void win(int64_t now, int finalSound = -1);
};
}
