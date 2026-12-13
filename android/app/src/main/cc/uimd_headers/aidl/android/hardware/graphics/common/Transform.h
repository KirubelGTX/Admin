#pragma once
#include <cstdint>
namespace aidl::android::hardware::graphics::common {
enum class Transform : int32_t { NONE = 0, FLIP_H = 1, FLIP_V = 2, ROT_90 = 4, ROT_180 = 3, ROT_270 = 7 };
}
