/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/DisplayConnectionType.aidl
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
enum class DisplayConnectionType : int32_t {
  Internal = 0,
  External = 1,
};

}  // namespace gui
}  // namespace android
}  // namespace aidl
namespace aidl {
namespace android {
namespace gui {
[[nodiscard]] static inline std::string toString(DisplayConnectionType val) {
  switch(val) {
  case DisplayConnectionType::Internal:
    return "Internal";
  case DisplayConnectionType::External:
    return "External";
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
constexpr inline std::array<aidl::android::gui::DisplayConnectionType, 2> enum_values<aidl::android::gui::DisplayConnectionType> = {
  aidl::android::gui::DisplayConnectionType::Internal,
  aidl::android::gui::DisplayConnectionType::External,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
