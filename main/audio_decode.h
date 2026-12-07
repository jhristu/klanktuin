#pragma once
#include "content.h"
#include <algorithm>

namespace kt {
constexpr uint32_t OutputRate = 22050;
inline int16_t mulaw(uint8_t u) {
    u = uint8_t(~u);
    const int sample = (((u & 15) << 3) + 132) << ((u >> 4) & 7);
    return int16_t((u & 128) ? 132 - sample : sample - 132);
}
inline size_t outputSamples(const Clip &c) {
    const size_t n = c.bytes / (c.encoding == Encoding::Pcm16 ? 2 : 1);
    if (c.rate == OutputRate) return n;
    return (uint64_t(n) * OutputRate + c.rate - 1) / c.rate;
}
inline int16_t sourceSample(const Clip &c, const uint8_t *blob, size_t i) {
    const uint8_t *p = blob + c.offset;
    return c.encoding == Encoding::Mulaw ? mulaw(p[i]) : int16_t(uint16_t(p[i*2]) | uint16_t(p[i*2+1]) << 8);
}
inline int16_t decodeSample(const Clip &c, const uint8_t *blob, size_t outputIndex) {
    const size_t count = c.bytes / (c.encoding == Encoding::Pcm16 ? 2 : 1);
    if (c.rate == OutputRate) return sourceSample(c, blob, std::min(outputIndex, count - 1));
    if (c.rate == OutputRate / 2) {
        const size_t i = std::min(outputIndex / 2, count - 1);
        const int a = sourceSample(c, blob, i);
        if (outputIndex % 2 == 0 || i == count - 1) return a;
        return int16_t((a + sourceSample(c, blob, i + 1)) / 2);
    }
    // Global sample index preserves interpolation phase across every output block.
    const uint64_t position = uint64_t(outputIndex) * c.rate;
    const size_t i = std::min<size_t>(position / OutputRate, count - 1);
    const int fraction = position % OutputRate;
    const int a = sourceSample(c, blob, i), b = sourceSample(c, blob, std::min(i+1,count-1));
    return int16_t((a * (int(OutputRate)-fraction) + b*fraction) / int(OutputRate));
}
}
