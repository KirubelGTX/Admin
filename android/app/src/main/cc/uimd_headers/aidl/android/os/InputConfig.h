/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl -I /home/Arch/aosp-native2/libs/input --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/input/android/os/InputConfig.aidl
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
namespace os {
enum class InputConfig : int32_t {
  DEFAULT = 0,
  NO_INPUT_CHANNEL = 1,
  NOT_VISIBLE = 2,
  NOT_FOCUSABLE = 4,
  NOT_TOUCHABLE = 8,
  DEPRECATED_PREVENT_SPLITTING = 16,
  DUPLICATE_TOUCH_TO_WALLPAPER = 32,
  IS_WALLPAPER = 64,
  PAUSE_DISPATCHING = 128,
  TRUSTED_OVERLAY = 256,
  WATCH_OUTSIDE_TOUCH = 512,
  SLIPPERY = 1024,
  DISABLE_USER_ACTIVITY = 2048,
  DROP_INPUT = 4096,
  DROP_INPUT_IF_OBSCURED = 8192,
  SPY = 16384,
  INTERCEPTS_STYLUS = 32768,
  CLONE = 65536,
  GLOBAL_STYLUS_BLOCKS_TOUCH = 131072,
  SENSITIVE_FOR_PRIVACY = 262144,
};

}  // namespace os
}  // namespace android
}  // namespace aidl
namespace aidl {
namespace android {
namespace os {
[[nodiscard]] static inline std::string toString(InputConfig val) {
  switch(val) {
  case InputConfig::DEFAULT:
    return "DEFAULT";
  case InputConfig::NO_INPUT_CHANNEL:
    return "NO_INPUT_CHANNEL";
  case InputConfig::NOT_VISIBLE:
    return "NOT_VISIBLE";
  case InputConfig::NOT_FOCUSABLE:
    return "NOT_FOCUSABLE";
  case InputConfig::NOT_TOUCHABLE:
    return "NOT_TOUCHABLE";
  case InputConfig::DEPRECATED_PREVENT_SPLITTING:
    return "DEPRECATED_PREVENT_SPLITTING";
  case InputConfig::DUPLICATE_TOUCH_TO_WALLPAPER:
    return "DUPLICATE_TOUCH_TO_WALLPAPER";
  case InputConfig::IS_WALLPAPER:
    return "IS_WALLPAPER";
  case InputConfig::PAUSE_DISPATCHING:
    return "PAUSE_DISPATCHING";
  case InputConfig::TRUSTED_OVERLAY:
    return "TRUSTED_OVERLAY";
  case InputConfig::WATCH_OUTSIDE_TOUCH:
    return "WATCH_OUTSIDE_TOUCH";
  case InputConfig::SLIPPERY:
    return "SLIPPERY";
  case InputConfig::DISABLE_USER_ACTIVITY:
    return "DISABLE_USER_ACTIVITY";
  case InputConfig::DROP_INPUT:
    return "DROP_INPUT";
  case InputConfig::DROP_INPUT_IF_OBSCURED:
    return "DROP_INPUT_IF_OBSCURED";
  case InputConfig::SPY:
    return "SPY";
  case InputConfig::INTERCEPTS_STYLUS:
    return "INTERCEPTS_STYLUS";
  case InputConfig::CLONE:
    return "CLONE";
  case InputConfig::GLOBAL_STYLUS_BLOCKS_TOUCH:
    return "GLOBAL_STYLUS_BLOCKS_TOUCH";
  case InputConfig::SENSITIVE_FOR_PRIVACY:
    return "SENSITIVE_FOR_PRIVACY";
  default:
    return std::to_string(static_cast<int32_t>(val));
  }
}
}  // namespace os
}  // namespace android
}  // namespace aidl
namespace ndk {
namespace internal {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc++17-extensions"
template <>
constexpr inline std::array<aidl::android::os::InputConfig, 20> enum_values<aidl::android::os::InputConfig> = {
  aidl::android::os::InputConfig::DEFAULT,
  aidl::android::os::InputConfig::NO_INPUT_CHANNEL,
  aidl::android::os::InputConfig::NOT_VISIBLE,
  aidl::android::os::InputConfig::NOT_FOCUSABLE,
  aidl::android::os::InputConfig::NOT_TOUCHABLE,
  aidl::android::os::InputConfig::DEPRECATED_PREVENT_SPLITTING,
  aidl::android::os::InputConfig::DUPLICATE_TOUCH_TO_WALLPAPER,
  aidl::android::os::InputConfig::IS_WALLPAPER,
  aidl::android::os::InputConfig::PAUSE_DISPATCHING,
  aidl::android::os::InputConfig::TRUSTED_OVERLAY,
  aidl::android::os::InputConfig::WATCH_OUTSIDE_TOUCH,
  aidl::android::os::InputConfig::SLIPPERY,
  aidl::android::os::InputConfig::DISABLE_USER_ACTIVITY,
  aidl::android::os::InputConfig::DROP_INPUT,
  aidl::android::os::InputConfig::DROP_INPUT_IF_OBSCURED,
  aidl::android::os::InputConfig::SPY,
  aidl::android::os::InputConfig::INTERCEPTS_STYLUS,
  aidl::android::os::InputConfig::CLONE,
  aidl::android::os::InputConfig::GLOBAL_STYLUS_BLOCKS_TOUCH,
  aidl::android::os::InputConfig::SENSITIVE_FOR_PRIVACY,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk

namespace android::os {
    using InputConfig = ::aidl::android::os::InputConfig;
}
