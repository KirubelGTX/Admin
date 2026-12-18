#pragma once
#include <cstdint>
namespace aidl::android::hardware::graphics::common {
enum class ChromaSiting : int32_t {
    NONE = 0,
    HORIZONTAL = 1,
    VERTICAL = 2,
    BOTH = 3,
};
}
