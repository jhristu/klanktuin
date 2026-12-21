#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace kt::gemini {
constexpr char Endpoint[]="wss://generativelanguage.googleapis.com/ws/"
    "google.ai.generativelanguage.v1beta.GenerativeService.BidiGenerateContent";
constexpr char Start[]=R"({"realtimeInput":{"activityStart":{}}})";
constexpr char End[]=R"({"realtimeInput":{"activityEnd":{}}})";
constexpr size_t FrameBytes=128*1024;
constexpr size_t ReplyBytes=30*24000*2;
constexpr size_t AudioBytes=3200;
constexpr size_t MessageBytes=4608;
bool setup(char *out,size_t capacity,const char *word);
bool audio(char *out,size_t capacity,const uint8_t *pcm,size_t bytes);

// One WebSocket producer, one playback consumer. Published PCM is immutable
// until the entire turn has been played and the next question starts.
struct Reply {
    char *frame;
    uint8_t *pcm;
    std::atomic<size_t> bytes{0};
    std::atomic<bool> ready{false},complete{false};
    std::atomic<const char *> error{nullptr};
    size_t used=0;
    void receive(const char *data,size_t length,bool final);
    void fail(const char *reason);
};
}
