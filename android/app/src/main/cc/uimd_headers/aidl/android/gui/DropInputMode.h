/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/35.0.0/aidl --lang=ndk --structured -I/home/Arch/aosp-native2/libs/gui -I/home/Arch/aosp-native2/libs/gui/aidl -I/home/Arch/aosp-native2/libs/input -I/home/Arch/hardware-interfaces/graphics/common/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/DropInputMode.aidl
 */
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <android/binder_enums.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace gui {
enum class DropInputMode : int32_t {
  NONE = 0,
  ALL = 1,
  OBSCURED = 2,
};

}  // namespace gui
}  // namespace android
}  // namespace aidl
namespace aidl {
namespace android {
namespace gui {
[[nodiscard]] static inline std::string toString(DropInputMode val) {
  switch(val) {
  case DropInputMode::NONE:
    return "NONE";
  case DropInputMode::ALL:
    return "ALL";
  case DropInputMode::OBSCURED:
    return "OBSCURED";
  default:
    return std::to_string(static_cast<int32_t>(val));
  }
}
}  // namespace gui
}  // namespace android
}  // namespace aidl
namespace ndk {
namespace internal {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc++17-extensions"
template <>
constexpr inline std::array<aidl::android::gui::DropInputMode, 3> enum_values<aidl::android::gui::DropInputMode> = {
  aidl::android::gui::DropInputMode::NONE,
  aidl::android::gui::DropInputMode::ALL,
  aidl::android::gui::DropInputMode::OBSCURED,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
