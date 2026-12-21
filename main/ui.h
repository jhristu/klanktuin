#pragma once
#include "engine/gfx.h"
#include "model.h"
#include <optional>

namespace kt {
enum class ArcadeGame;
enum class PowerState { Battery, Usb, Charging };
struct Settings { int volume = 2, brightness = 2; bool audioOk = true, wifiConnected = false; };
enum class UiAction { None, Volume, Brightness, Sleep, TimingChanged };
class Ui {
public:
    explicit Ui(wc::Gfx &gfx) : g_(gfx) {}
    static int chargeStep(int64_t now) {
        constexpr int steps[]={0,1,2,2,0};
        return steps[(now/500)%5];
    }
    void draw(const Model &, const Settings &, int64_t now, int batteryPercent = -1,
              PowerState power = PowerState::Battery, std::optional<ArcadeGame> pickerPressed = {});
    UiAction tap(Model &, const Settings &, int x, int y, int64_t now);
    void press(Model &, const Settings &, int x, int y, int64_t now);
    void label(Label, int cx, int cy, wc::Color ink);
    void image(const Image &, int cx, int cy, wc::Color ink);
    void rounded(int cx, int cy, int w, int h, int radius, wc::Color color);
    void menuBackground();
    void menuKey(int cx,int cy,int w,int h,wc::Color color);
private:
    wc::Gfx &g_;
    void icon(Icon, int cx, int cy, wc::Color ink);
    void letter(int tile, int cx, int cy, int width);
    void picture(int id, int cx, int cy);
    void speaker(int cx, int cy, wc::Color ink);
    void batteryStatus(int percent, PowerState power, int64_t now, bool wifiConnected);
    void drawTiming(const SessionTiming &);
    void playBackground(Mode mode);
    void playCard(int cx, int cy, int w, int h, wc::Color fill, wc::Color border = 0,
                  bool raised = true, int press = 0);
    void gameLetter(int tile, int cx, int cy, int width);
    void gamePicture(int id, int cx, int cy, int size);
    void completion(int64_t elapsed,int cy);
};
int tileWidth(int count);
int tileX(int index, int count);
int trayY(int count);
}
