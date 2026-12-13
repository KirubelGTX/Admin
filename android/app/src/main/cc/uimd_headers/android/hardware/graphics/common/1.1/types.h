#pragma once
#include <cstdint>
#include <array>
#include <vector>
#include <string>

namespace android::hardware::graphics::common::V1_0 {

enum class PixelFormat : int32_t {
    UNSPECIFIED = 0, RGBA_8888 = 1, RGBX_8888 = 2, RGB_888 = 3, RGB_565 = 4,
    BGRA_8888 = 5, YCBCR_422_SP = 16, YCRCB_420_SP = 17, YCBCR_422_I = 20,
    RGBA_FP16 = 22, RAW16 = 32, BLOB = 33, IMPLEMENTATION_DEFINED = 34,
    YCBCR_420_888 = 35, RAW_OPAQUE = 36, RAW10 = 37, RAW12 = 38,
    RGBA_1010102 = 43, Y8 = 538982489, Y16 = 540422489, YV12 = 842094169,
};

enum class ColorMode : int32_t {
    NATIVE = 0, STANDARD_BT601_625 = 1, STANDARD_BT601_625_UNADJUSTED = 2,
    STANDARD_BT601_525 = 3, STANDARD_BT601_525_UNADJUSTED = 4,
    STANDARD_BT709 = 5, DCI_P3 = 6, SRGB = 7, ADOBE_RGB = 8, DISPLAY_P3 = 9,
    BT2020 = 10, BT2100_PQ = 11, BT2100_HLG = 12,
};

enum class Dataspace : int32_t {
    UNKNOWN = 0,
    ARGB_8888 = 1,
    RGBX_8888 = 2,
    RGB_888 = 3,
    RGB_565 = 4,
    BGRA_8888 = 5,
    YCBCR_422_SP = 16,
    YCRCB_420_SP = 17,
    YCBCR_422_I = 20,
    RGBA_FP16 = 22,
    RAW16 = 32,
    BLOB = 33,
    IMPLEMENTATION_DEFINED = 34,
    YCBCR_420_888 = 35,
    RAW_OPAQUE = 36,
    RAW10 = 37,
    RAW12 = 38,
    RGBA_1010102 = 43,
    V0_SRGB = 142671872,
    V0_SRGB_LINEAR = 138412032,
    V0_SCRGB = 138477568,
    V0_SCRGB_LINEAR = 34865152,
    V0_BT2020 = 142737408,
    V0_BT2020_PQ = 142803944,
};

enum class RenderIntent : int32_t { COLORIMETRIC = 0, ENHANCE = 1, TONE_MAP_COLORIMETRIC = 2, TONE_MAP_ENHANCE = 3 };

struct ColorTransform { std::array<float, 16> matrix; };
}

namespace android::hardware::graphics::common::V1_1 {
using PixelFormat = android::hardware::graphics::common::V1_0::PixelFormat;
using ColorMode = android::hardware::graphics::common::V1_0::ColorMode;
using Dataspace = android::hardware::graphics::common::V1_0::Dataspace;
using RenderIntent = android::hardware::graphics::common::V1_0::RenderIntent;
using ColorTransform = android::hardware::graphics::common::V1_0::ColorTransform;
}
