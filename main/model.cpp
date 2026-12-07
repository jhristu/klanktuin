#include "model.h"
#include <algorithm>

namespace kt {
uint32_t Model::random() {
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    return rng_;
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
    hint = false; wrong = lit = -1;
    shakeUntil = litUntil = 0;
    nudgeAt_ = now + 4500;
    dirty = true;
    if (mode == Mode::Listen) {
        target = random() % soundCount;
        choices[0] = target;
        choices[1] = (target + 1 + random() % (soundCount - 1)) % soundCount;
        if (random() & 1) std::swap(choices[0], choices[1]);
        plan_.clip(target);
        return;
    }
    word = random() % wordCount;
    if (wordCount > 1 && word == lastWord_) word = (word + 1) % wordCount;
    lastWord_ = word;
    pictures[0] = current().picture;
    pictures[1] = words[(word + 1 + random() % (wordCount - 1)) % wordCount].picture;
    if (random() & 1) std::swap(pictures[0], pictures[1]);
    const auto &w = current();
    std::fill_n(used, 8, false);
    std::copy(w.tiles, w.tiles + w.length, tray);
    for (int i = w.length - 1; i > 0; --i) std::swap(tray[i], tray[random() % (i + 1)]);
    if (std::equal(tray, tray + w.length, w.tiles)) {
        for (int i = 1; i < w.length; ++i) if (tray[i] != tray[0]) { std::swap(tray[0], tray[i]); break; }
    }
    if (mode == Mode::Build) appendWord();
}
void Model::choose() { beginPlan(); screen = Screen::Choose; dirty = true; }
void Model::menu() {
    menuTaps_ = 0;
    if (screen == Screen::Menu) return;
    beforeMenu = screen;
    // A cancelled success sequence must not leave WIN waiting forever.
    if (beforeMenu == Screen::Win) beforeMenu = Screen::Play;
    screen = Screen::Menu; beginPlan(); dirty = true;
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
void Model::win(int64_t now, int finalSound) {
    beginPlan();
    if (finalSound >= 0) { plan_.clip(finalSound); plan_.gap(100); }
    plan_.clip(chimeClip);
    if (mode != Mode::Listen) { plan_.gap(180); appendWord(); }
    screen = Screen::Win; winStarted = now; winAfter_ = now + 1300;
    wrong = -1; dirty = true;
}
void Model::answer(int index, int64_t now) {
    if (screen != Screen::Play || muted || index < 0) return;
    nudgeAt_ = now + 4500;
    if (mode == Mode::Listen) {
        if (index >= 2) return;
        if (choices[index] == target) { win(now); return; }
        beginPlan(); plan_.clip(choices[index]); plan_.gap(550); plan_.clip(target);
    } else if (mode == Mode::Read) {
        if (index >= 2) return;
        if (pictures[index] == current().picture) { win(now); return; }
    } else {
        if (index >= current().length || used[index]) return;
        if (tray[index] == current().tiles[filled]) {
            used[index] = true; lit = filled++; litUntil = now + 700;
            wrong = -1; dirty = true;
            if (filled == current().length) win(now, tileSounds[tray[index]]);
            else { beginPlan(); plan_.clip(tileSounds[tray[index]]); }
            return;
        }
        beginPlan(); plan_.clip(tileSounds[tray[index]]);
        if (mistakes >= 1) { plan_.gap(550); plan_.clip(tileSounds[current().tiles[filled]]); }
    }
    ++mistakes; hint = mistakes >= 2;
    wrong = index; shakeUntil = now + 350; dirty = true;
}
void Model::hearTile(int index, bool placed, int64_t now) {
    if (muted || screen != Screen::Play || index < 0) return;
    const int count = placed ? filled : current().length;
    if (index >= count) return;
    beginPlan(); plan_.clip(tileSounds[current().tiles[index]]);
    lit = index; litUntil = now + 550; nudgeAt_ = now + 4500; dirty = true;
}
void Model::addPracticeTime(int64_t elapsed) {
    if (!muted && (screen == Screen::Play || screen == Screen::Win) && elapsed > 0) {
        practiceMs_ = std::min(PracticeMs, practiceMs_ + elapsed);
    }
}
int64_t Model::breakRemaining(int64_t now) const {
    return screen == Screen::Break ? std::max<int64_t>(0, breakUntil_ - now) : 0;
}
void Model::enterArcade() {
    if (screen == Screen::ArcadePicker) {
        screen = Screen::Arcade;
        dirty = true;
    }
}
void Model::leaveArcade(int64_t now) {
    if (screen == Screen::Break) round(now);
    else if (screen == Screen::Arcade || screen == Screen::ArcadePicker) {
        screen = screen == Screen::Arcade ? Screen::ArcadePicker : Screen::Menu;
        dirty = true;
    }
}
void Model::tick(int64_t now, bool speaking) {
    if ((screen != Screen::Play && screen != Screen::Win) || muted) return;
    if (lit >= 0 && now >= litUntil) { lit = -1; dirty = true; }
    if (wrong >= 0) { if (now >= shakeUntil) wrong = -1; dirty = true; }
    if (screen == Screen::Win) {
        if (now - winStarted < 900) dirty = true;
        // Playback includes final phoneme, chime, whole word, and output drain.
        if (!planPending_ && !speaking && now >= winAfter_) {
            if (practiceMs_ == PracticeMs) {
                practiceMs_ = 0;
                breakUntil_ = now + BreakMs;
                screen = Screen::Break;
                dirty = true;
            } else {
                round(now);
            }
        }
        return;
    }
    if (speaking || planPending_) nudgeAt_ = now + 4500;
    if (mode == Mode::Build && !speaking && !planPending_ && now >= nudgeAt_) {
        beginPlan(); plan_.clip(tileSounds[current().tiles[filled]]);
        lit = filled; litUntil = now + 700; nudgeAt_ = now + 4500; dirty = true;
    }
}
}
