/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/Rotation.aidl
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
enum class Rotation : int32_t {
  Rotation0 = 0,
  Rotation90 = 1,
  Rotation180 = 2,
  Rotation270 = 3,
};

}  // namespace gui
}  // namespace android
}  // namespace aidl
namespace aidl {
namespace android {
namespace gui {
[[nodiscard]] static inline std::string toString(Rotation val) {
  switch(val) {
  case Rotation::Rotation0:
    return "Rotation0";
  case Rotation::Rotation90:
    return "Rotation90";
  case Rotation::Rotation180:
    return "Rotation180";
  case Rotation::Rotation270:
    return "Rotation270";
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
constexpr inline std::array<aidl::android::gui::Rotation, 4> enum_values<aidl::android::gui::Rotation> = {
  aidl::android::gui::Rotation::Rotation0,
  aidl::android::gui::Rotation::Rotation90,
  aidl::android::gui::Rotation::Rotation180,
  aidl::android::gui::Rotation::Rotation270,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
