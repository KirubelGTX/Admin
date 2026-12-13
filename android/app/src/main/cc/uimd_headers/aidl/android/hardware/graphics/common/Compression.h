#pragma once
#include <cstdint>
namespace aidl::android::hardware::graphics::common {
enum class Compression : int32_t {
    NONE = 0,
    FRONT_BUFFER = 1,
};
}
