#pragma once
#include <cstdint>

namespace aidl::android::hardware::graphics::common {

struct DisplayDecorationSupport {
    int32_t format;
    int32_t alphaInterpretation;
};

}  // namespace aidl::android::hardware::graphics::common
