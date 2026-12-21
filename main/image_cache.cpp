#include "image_cache.h"
#include <cstdlib>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#include "miniz.h"
#else
#include <zlib.h>
#endif

namespace kt {
namespace {
// Decoded reading artwork and UI masks. Indexed arcade art draws from flash.
constexpr size_t Slots = 18;
const Image *keys[Slots]{};
uint8_t *storage;
size_t nextSlot;
size_t stride() { return (maxImageBytes + 3) & ~size_t(3); }

bool inflateImage(const Image &im, uint8_t *out, size_t bytes) {
#ifdef ESP_PLATFORM
    // Keep the ROM inflater's working state off the UI task's stack.
    static tinfl_decompressor decoder;
    tinfl_init(&decoder);
    size_t input = im.packedBytes, output = bytes;
    const auto status = tinfl_decompress(&decoder, assets + im.offset, &input,
        out, out, &output, TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
    return status == TINFL_STATUS_DONE && output == bytes;
#else
    uLongf output = bytes;
    return uncompress(out, &output, assets + im.offset, im.packedBytes) == Z_OK && output == bytes;
#endif
}
}

bool initImageCache() {
    if (!storage) {
#ifdef ESP_PLATFORM
        storage = static_cast<uint8_t *>(heap_caps_malloc(Slots * stride(), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
#else
        storage = static_cast<uint8_t *>(std::malloc(Slots * stride()));
#endif
    }
    return storage != nullptr;
}

const uint8_t *imagePixels(const Image &im) {
    for (size_t i = 0; i < Slots; ++i)
        if (keys[i] && keys[i]->offset == im.offset) return storage + i * stride();
    const size_t bytes = size_t(im.w) * im.h * (im.mask ? 1 : 3);
    if (!storage || bytes > maxImageBytes || im.offset > assetBytes || im.packedBytes > assetBytes - im.offset)
        return nullptr;
    uint8_t *out = storage + nextSlot * stride();
    keys[nextSlot] = nullptr;
    if (!inflateImage(im, out, bytes)) return nullptr;
    keys[nextSlot] = &im;
    nextSlot = (nextSlot + 1) % Slots;
    return out;
}
}
