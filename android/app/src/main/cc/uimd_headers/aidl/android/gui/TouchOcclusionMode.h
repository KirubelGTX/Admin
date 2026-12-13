/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/TouchOcclusionMode.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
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
enum class TouchOcclusionMode : int32_t {
  BLOCK_UNTRUSTED = 0,
  USE_OPACITY = 1,
  ALLOW = 2,
  ftl_last = 2,
};

}  // namespace gui
}  // namespace android
}  // namespace aidl
namespace aidl {
namespace android {
namespace gui {
[[nodiscard]] static inline std::string toString(TouchOcclusionMode val) {
  switch(val) {
  case TouchOcclusionMode::BLOCK_UNTRUSTED:
    return "BLOCK_UNTRUSTED";
  case TouchOcclusionMode::USE_OPACITY:
    return "USE_OPACITY";
  case TouchOcclusionMode::ALLOW:
    return "ALLOW";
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
constexpr inline std::array<aidl::android::gui::TouchOcclusionMode, 4> enum_values<aidl::android::gui::TouchOcclusionMode> = {
  aidl::android::gui::TouchOcclusionMode::BLOCK_UNTRUSTED,
  aidl::android::gui::TouchOcclusionMode::USE_OPACITY,
  aidl::android::gui::TouchOcclusionMode::ALLOW,
  aidl::android::gui::TouchOcclusionMode::ftl_last,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk

namespace android::gui {
    using TouchOcclusionMode = ::aidl::android::gui::TouchOcclusionMode;
}
