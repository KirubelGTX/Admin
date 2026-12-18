#pragma once
#include <cstdint>
#include <optional>
namespace aidl::android::hardware::graphics::common {

struct XyColor {
    float x{0.0f};
    float y{0.0f};
};

struct ExtendableType {
    std::string name;
    int64_t value{0};
};

struct Smpte2086 {
    std::optional<XyColor> primaryRed;
    std::optional<XyColor> primaryGreen;
    std::optional<XyColor> primaryBlue;
    std::optional<XyColor> whitePoint;
    std::optional<float> maxLuminance;
    std::optional<float> minLuminance;
};

}
