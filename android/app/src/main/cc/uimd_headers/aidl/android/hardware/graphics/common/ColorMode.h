#pragma once
#include <cstdint>
namespace aidl::android::hardware::graphics::common {
enum class ColorMode : int32_t { INVALID = -1, NATIVE = 0, STANDARD_BT601_625 = 1, STANDARD_BT601_625_UNADJUSTED = 2, STANDARD_BT601_525 = 3, STANDARD_BT601_525_UNADJUSTED = 4, STANDARD_BT709 = 5, DCI_P3 = 6, SRGB = 7, ADOBE_RGB = 8, DISPLAY_P3 = 9, BT2020 = 10, BT2100_PQ = 11, BT2100_HLG = 12, DISPLAY_BT2020 = 13 };
}
