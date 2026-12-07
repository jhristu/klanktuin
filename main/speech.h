#pragma once
#include "model.h"
namespace kt::speech {
bool init();
// Replaces foreground audio, preserving the loop position if the music is unchanged.
void submit(const Plan &plan, uint16_t music = NoClip);
bool busy();
bool healthy();
void volume(int level);
// Call only after submitting an empty plan and waiting for busy() == false.
void amplifier(bool enabled);
}
