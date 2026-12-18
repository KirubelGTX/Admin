/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/CachingHint.aidl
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
enum class CachingHint : int32_t {
  Disabled = 0,
  Enabled = 1,
};

}  // namespace gui
}  // namespace android
}  // namespace aidl
namespace aidl {
namespace android {
namespace gui {
[[nodiscard]] static inline std::string toString(CachingHint val) {
  switch(val) {
  case CachingHint::Disabled:
    return "Disabled";
  case CachingHint::Enabled:
    return "Enabled";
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
constexpr inline std::array<aidl::android::gui::CachingHint, 2> enum_values<aidl::android::gui::CachingHint> = {
  aidl::android::gui::CachingHint::Disabled,
  aidl::android::gui::CachingHint::Enabled,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
