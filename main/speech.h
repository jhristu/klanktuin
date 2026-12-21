#pragma once
#include "model.h"
namespace kt::speech {
bool init();
// Replaces foreground audio, preserving the loop position if the music is unchanged.
void submit(const Plan &plan, uint16_t music = NoClip);
bool busy();
bool healthy();
void volume(int level);
// Called only while the UI has stopped submitting plans and the worker is idle.
bool beginRecording();
bool readMicrophone(int16_t *mono, size_t count);
bool endRecording();
bool writeVoice(const int16_t *pcm, size_t count);
// Submit an empty plan and allow it to drain before putting audio to sleep.
void sleep(bool sleeping);
}
