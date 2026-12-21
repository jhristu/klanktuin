#include "model.h"
#include <algorithm>

namespace kt {
namespace {
constexpr uint8_t ShortReviewWait = 3, LongReviewWait = 8, ReviewGap = 2;
// Four bytes of content identity followed by the mode's review gap.
constexpr size_t ReviewHeaderSize = 5;

uint32_t reviewCrc(Mode mode) { return mode == Mode::Listen ? soundReviewCrc : wordReviewCrc; }
}

Model::Model(uint32_t seed) : rng_(seed ? seed : 1) {
    review_[int(Mode::Listen)].items.resize(soundCount);
    review_[int(Mode::Read)].items.resize(wordCount);
    review_[int(Mode::Build)].items.resize(wordCount);
}

std::vector<uint8_t> Model::reviewData(Mode m) const {
    const auto &review = review_[int(m)];
    std::vector<uint8_t> data;
    data.reserve(ReviewHeaderSize + 2 * review.items.size());
    const uint32_t crc = reviewCrc(m);
    for (int shift = 0; shift < 32; shift += 8) data.push_back(uint8_t(crc >> shift));
    data.push_back(review.gap);
    for (const auto &item : review.items) {
        data.push_back(item.stage);
        data.push_back(item.wait);
    }
    return data;
}

void Model::restoreReview(Mode m, const std::vector<uint8_t> &data) {
    auto &review = review_[int(m)];
    if (data.size() != ReviewHeaderSize + 2 * review.items.size() || data[4] > ReviewGap) return;
    const uint32_t crc = reviewCrc(m);
    for (int i = 0; i < 4; ++i)
        if (data[i] != uint8_t(crc >> (8 * i))) return;
    for (size_t i = ReviewHeaderSize; i < data.size(); i += 2) {
        const uint8_t stage = data[i], wait = data[i + 1];
        if (stage > 2 || wait > (stage == 2 ? LongReviewWait : stage == 1 ? ShortReviewWait : 0)) return;
    }
    review.gap = data[4];
    for (size_t i = 0; i < review.items.size(); ++i)
        review.items[i] = {data[ReviewHeaderSize + 2 * i], data[ReviewHeaderSize + 2 * i + 1]};
    review.dirty = false;
}

uint32_t Model::random() {
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    return rng_;
}
int Model::pickTarget(int previous) {
    const auto &review = review_[int(mode)];
    int due = -1, ordinary = -1;
    unsigned dueCount = 0, ordinaryCount = 0;
    for (int i = 0; i < int(review.items.size()); ++i) {
        if (i == previous) continue;
        const auto &item = review.items[i];
        if (!item.stage) {
            if (random() % ++ordinaryCount == 0) ordinary = i;
        } else if (!review.gap && !item.wait) {
            if (random() % ++dueCount == 0) due = i;
        }
    }
    reviewRound_ = due >= 0;
    if (reviewRound_) return due;
    if (ordinary >= 0) return ordinary;
    // Keep the game playable even when every item except the last is in review.
    int fallback = random() % review.items.size();
    if (fallback == previous && review.items.size() > 1)
        fallback = (fallback + 1) % review.items.size();
    return fallback;
}

void Model::judgeRound(bool missed) {
    if (roundJudged_) return;
    roundJudged_ = true;
    auto &review = review_[int(mode)];
    const size_t index = mode == Mode::Listen ? target : word;
    for (size_t i = 0; i < review.items.size(); ++i) {
        if (i != index && review.items[i].wait) {
            --review.items[i].wait;
            review.dirty = true;
        }
    }
    if (reviewRound_) {
        review.gap = ReviewGap;
        review.dirty = true;
    } else if (review.gap) {
        --review.gap;
        review.dirty = true;
    }
    auto &item = review.items[index];
    if (missed) {
        item = {1, ShortReviewWait};
        review.dirty = true;
    } else if (reviewRound_) {
        if (roundAssisted_) item.wait = ShortReviewWait;
        else item = item.stage == 1 ? ReviewItem{2, LongReviewWait} : ReviewItem{};
    }
}

void Model::beginPlan() { plan_ = Plan{}; planPending_ = true; }
bool Model::takePlan(Plan &out) {
    if (!planPending_) return false;
    out = muted ? Plan{} : plan_;
    planPending_ = false;
    return true;
}
void Model::appendWord() {
    const auto &w = current();
    if (w.clip != NoClip) { plan_.clip(w.clip); return; }
    for (int i = 0; i < w.length; ++i) {
        if (i) plan_.gap(140);
        plan_.clip(tileSounds[w.tiles[i]]);
    }
}
void Model::start(Mode m, int64_t now) { mode = m; round(now); }
void Model::round(int64_t now) {
    beginPlan();
    screen = Screen::Play;
    hasRound_ = true;
    mistakes = filled = 0;
    roundJudged_ = roundAssisted_ = false;
    hint = false; wrong = lit = -1;
    shakeUntil = litUntil = 0;
    tap_ = {};
    nudgeAt_ = now + 4500;
    dirty = true;
    if (mode == Mode::Listen) {
        target = pickTarget(lastSound_);
        lastSound_ = target;
        choices[0] = target;
        for (int i = 1; i < ListenChoiceCount; ++i) {
            uint8_t candidate;
            do {
                candidate = random() % soundCount;
            } while (std::find(choices, choices + i, candidate) != choices + i);
            choices[i] = candidate;
        }
        for (int i = ListenChoiceCount - 1; i > 0; --i)
            std::swap(choices[i], choices[random() % (i + 1)]);
        plan_.clip(target);
        return;
    }
    word = pickTarget(lastWord_);
    lastWord_ = word;
    if (mode == Mode::Read) {
        pictures[0] = current().picture;
        for (int i = 1; i < ReadChoiceCount; ++i) {
            uint16_t candidate;
            do {
                candidate = words[random() % wordCount].picture;
            } while (std::find(pictures, pictures + i, candidate) != pictures + i);
            pictures[i] = candidate;
        }
        for (int i = ReadChoiceCount - 1; i > 0; --i)
            std::swap(pictures[i], pictures[random() % (i + 1)]);
        return;
    }
    const auto &w = current();
    std::fill_n(used, 8, false);
    std::copy(w.tiles, w.tiles + w.length, tray);
    for (int i = w.length - 1; i > 0; --i) std::swap(tray[i], tray[random() % (i + 1)]);
    if (std::equal(tray, tray + w.length, w.tiles, [](uint8_t a, uint8_t b) {
            return tileSpellings[a] == tileSpellings[b];
        })) {
        for (int i = 1; i < w.length; ++i) {
            if (tileSpellings[tray[i]] == tileSpellings[tray[0]]) continue;
            std::swap(tray[0], tray[i]);
            break;
        }
    }
    appendWord();
}
void Model::choose() { beginPlan(); screen = Screen::Choose; tap_ = {}; dirty = true; }
void Model::menu() {
    menuTaps_ = 0;
    if (screen == Screen::Menu) return;
    if (screen != Screen::Timing) beforeMenu = screen;
    // A cancelled success sequence must not leave WIN waiting forever.
    if (beforeMenu == Screen::Win) beforeMenu = Screen::Play;
    tap_ = {};
    screen = Screen::Menu; beginPlan(); dirty = true;
}
void Model::openTiming() {
    if (screen != Screen::Menu) return;
    menuTaps_ = 0;
    screen = Screen::Timing;
    dirty = true;
}
void Model::trackMenuTap(bool footer, int64_t now) {
    if (screen != Screen::Menu) return;
    constexpr int64_t TapWindowMs = 1100;
    if (!footer || now - firstMenuTap_ > TapWindowMs) menuTaps_ = 0;
    if (!footer) return;
    if (menuTaps_ == 0) firstMenuTap_ = now;
    if (++menuTaps_ == 3) {
        menuTaps_ = 0;
        screen = Screen::ArcadePicker;
        beginPlan();
        dirty = true;
    }
}
void Model::resume(int64_t now) {
    if (screen != Screen::Menu) return;
    // The menu's on-screen actions start a fresh round when opened from the chooser.
    if (beforeMenu == Screen::Choose) { round(now); return; }
    continueRound(now);
}
void Model::cycleScreen(int64_t now) {
    if (screen == Screen::Menu) choose();
    else if (screen == Screen::Choose && hasRound_) continueRound(now);
    else menu();
}
void Model::continueRound(int64_t now) {
    screen = Screen::Play;
    if (mode == Mode::Build && filled == current().length) round(now);
    else if (mode == Mode::Listen) replay();
    nudgeAt_ = now + 4500; dirty = true;
}
void Model::setMuted(bool value, int64_t now) {
    muted = value; beginPlan(); dirty = true;
    if (!value && screen == Screen::Play && mode == Mode::Listen) plan_.clip(target);
    nudgeAt_ = now + 4500;
}
void Model::previewSound(uint16_t clip) {
    beginPlan();
    plan_.clip(clip);
}
void Model::replay() {
    beginPlan();
    if (mode == Mode::Listen) plan_.clip(target); else appendWord();
}
void Model::animateTap(TapControl control, int index, int64_t now) {
    // A card the finger is still on keeps its press, so it springs back from the bottom
    // instead of replaying the dip.
    if (tap_.control == control && tap_.index == index && tap_.releasedAt < 0)
        tap_.releasedAt = now;
    else
        tap_ = {control, index, now, now};
    dirty = true;
}
void Model::pressTap(TapControl control, int index, int64_t now) {
    const Screen target = control == TapControl::Dial ? Screen::Choose : Screen::Play;
    if (screen != target || muted || control == TapControl::None) return;
    if (tap_.control == control && tap_.index == index && tap_.releasedAt < 0) return;
    tap_ = {control, index, now, -1};
    dirty = true;
}
void Model::releaseTap(int64_t now) {
    if (tap_.control == TapControl::None || tap_.releasedAt >= 0) return;
    if (tap_.control == TapControl::Dial) tap_ = {};
    else tap_.releasedAt = now;
    dirty = true;
}
void Model::tapReplay(int64_t now) {
    if (screen != Screen::Play || muted) return;
    replay();
    animateTap(TapControl::Replay, 0, now);
}
void Model::win(int64_t now, int finalSound) {
    judgeRound(false);
    beginPlan();
    if (finalSound >= 0) { plan_.clip(finalSound); plan_.gap(100); }
    plan_.clip(chimeClip);
    if (mode != Mode::Listen) { plan_.gap(180); appendWord(); }
    screen = Screen::Win; winStarted = now; winAfter_ = now + 1300;
    wrong = -1; dirty = true;
}
bool Model::matchesNextTile(int index) const {
    const auto &w = current();
    return index >= 0 && index < w.length && !used[index] && filled < w.length &&
           tileSpellings[tray[index]] == tileSpellings[w.tiles[filled]];
}

void Model::answer(int index, int64_t now) {
    if (screen != Screen::Play || muted || index < 0) return;
    nudgeAt_ = now + 4500;
    if (mode == Mode::Build ? index >= current().length || used[index]
                            : index >= (mode == Mode::Read ? ReadChoiceCount : ListenChoiceCount)) return;
    animateTap(TapControl::Answer, index, now);
    if (mode == Mode::Listen) {
        if (choices[index] == target) { win(now); return; }
        beginPlan(); plan_.clip(choices[index]); plan_.gap(550); plan_.clip(target);
    } else if (mode == Mode::Read) {
        if (pictures[index] == current().picture) { win(now); return; }
    } else {
        if (matchesNextTile(index)) {
            const auto sound = tileSounds[current().tiles[filled]];
            used[index] = true; lit = filled++; litUntil = now + 700;
            wrong = -1; dirty = true;
            if (filled == current().length) win(now, sound);
            else { beginPlan(); plan_.clip(sound); }
            return;
        }
        beginPlan(); plan_.clip(tileSounds[tray[index]]);
        if (mistakes >= 1) { plan_.gap(550); plan_.clip(tileSounds[current().tiles[filled]]); }
    }
    judgeRound(true);
    ++mistakes; hint = mistakes >= 2;
    wrong = index; shakeUntil = now + 350; dirty = true;
}
void Model::hearTile(int index, bool placed, int64_t now) {
    if (muted || screen != Screen::Play || index < 0) return;
    const int count = placed ? filled : current().length;
    if (index >= count) return;
    beginPlan(); plan_.clip(tileSounds[current().tiles[index]]);
    lit = index; litUntil = now + 550; nudgeAt_ = now + 4500;
    animateTap(TapControl::WordTile, index, now);
}
void Model::addPracticeTime(int64_t elapsed) {
    if (!muted && (screen == Screen::Play || screen == Screen::Win) && elapsed > 0) {
        constexpr int64_t maxPracticeMs = durationSeconds(Duration::Long) * 1000;
        practiceMs_ = std::min(maxPracticeMs, practiceMs_ + elapsed);
    }
}
int64_t Model::breakRemaining(int64_t now) const {
    return screen == Screen::Break ? std::max<int64_t>(0, breakUntil_ - now) : 0;
}
void Model::beginBreak(int64_t now) {
    if (screen != Screen::BreakIntro) return;
    breakUntil_ = now + durationSeconds(timing.arcadeBreak) * 1000;
    screen = Screen::Break;
    dirty = true;
}
void Model::enterArcade() {
    if (screen == Screen::ArcadePicker) {
        screen = Screen::Arcade;
        dirty = true;
    }
}
void Model::leaveArcade(int64_t now) {
    if (screen == Screen::BreakIntro || screen == Screen::Break) round(now);
    else if (screen == Screen::Arcade || screen == Screen::ArcadePicker) {
        screen = screen == Screen::Arcade ? Screen::ArcadePicker : Screen::Menu;
        dirty = true;
    }
}
void Model::tick(int64_t now, bool speaking) {
    if ((screen != Screen::Play && screen != Screen::Win) || muted) return;
    if (tap_.control != TapControl::None) {
        // A held card needs no repaint; once the finger lifts it travels up.
        if (tap_.releasedAt >= 0) {
            if (now - tap_.releasedAt >= TapAnimation::DurationMs) { tap_ = {}; }
            dirty = true;
        }
    }
    if (lit >= 0 && now >= litUntil) { lit = -1; dirty = true; }
    if (wrong >= 0) { if (now >= shakeUntil) wrong = -1; dirty = true; }
    if (screen == Screen::Win) {
        if (now - winStarted < 900) dirty = true;
        // Playback includes final phoneme, chime, whole word, and output drain.
        if (!planPending_ && !speaking && now >= winAfter_) {
            if (practiceMs_ >= durationSeconds(timing.practice) * 1000) {
                practiceMs_ = 0;
                screen = Screen::BreakIntro;
                dirty = true;
            } else {
                round(now);
            }
        }
        return;
    }
    if (speaking || planPending_) nudgeAt_ = now + 4500;
    if (mode == Mode::Build && !speaking && !planPending_ && now >= nudgeAt_) {
        roundAssisted_ = true;
        beginPlan(); plan_.clip(tileSounds[current().tiles[filled]]);
        lit = filled; litUntil = now + 700; nudgeAt_ = now + 4500; dirty = true;
    }
}
}
