#pragma once
#include "content.h"

namespace kt {
bool initImageCache();
// The UI task consumes the returned pixels before requesting another image.
const uint8_t *imagePixels(const Image &image);
}
