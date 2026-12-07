#pragma once
#include "engine/gfx.h"
#include "model.h"

namespace kt {
struct Settings { int volume = 2, brightness = 2; bool audioOk = true; };
enum class UiAction { None, Volume, Brightness, Sleep };
class Ui {
public:
    explicit Ui(wc::Gfx &gfx) : g_(gfx) {}
    void draw(const Model &, const Settings &, int64_t now, int batteryPercent = -1);
    UiAction tap(Model &, const Settings &, int x, int y, int64_t now);
private:
    wc::Gfx &g_;
    void card(int cx, int cy, int w, int h, wc::Color fill, wc::Color border = 0);
    void image(const Image &, int cx, int cy, wc::Color ink);
    void label(Label, int cx, int cy, wc::Color ink);
    void icon(Icon, int cx, int cy, wc::Color ink);
    void letter(int tile, int cx, int cy, int width);
    void picture(int id, int cx, int cy);
    void speaker(int cx, int cy, wc::Color ink);
    void batteryStatus(int percent);
    void playBackground(Mode mode);
    void rounded(int cx, int cy, int w, int h, int radius, wc::Color color);
    void playCard(int cx, int cy, int w, int h, wc::Color fill, wc::Color border = 0,
                  bool raised = true);
    void gameLetter(int tile, int cx, int cy, int width);
    void gamePicture(int id, int cx, int cy, int size);
    void completion(int64_t elapsed);
};
int tileWidth(int count);
int tileX(int index, int count);
int trayY(int count);
}
