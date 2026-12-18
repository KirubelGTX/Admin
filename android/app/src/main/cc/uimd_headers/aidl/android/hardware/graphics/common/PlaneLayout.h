#pragma once
#include <cstdint>
#include <vector>
namespace aidl::android::hardware::graphics::common {
struct PlaneLayout {
    int64_t offsetInBytes{0};
    int64_t sampleIncrementInBits{0};
    int64_t strideInBytes{0};
    int64_t widthInSamples{0};
    int64_t heightInSamples{0};
    int64_t totalSizeInBytes{0};
    int32_t horizontalSubsampling{0};
    int32_t verticalSubsampling{0};
};
}
