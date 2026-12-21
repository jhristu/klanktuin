#pragma once
#include "display.h"
#include "model.h"

namespace kt::assistant {
// Probe the hardware and configuration without starting the mic or radio.
void checkSetup();
// Keep the station active while settings can display its live link status.
bool settingsWifi(bool visible);
// Stop the station immediately, including any post-chat keep-alive.
void powerOffWifi();
// Modal: the caller suspends normal input and plan submission until return.
void run(wc::Gfx &gfx,Display &display,const Model &model,int64_t pressedAt);
}
