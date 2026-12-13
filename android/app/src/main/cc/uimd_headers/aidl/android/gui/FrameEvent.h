/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/FrameEvent.aidl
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
enum class FrameEvent : int32_t {
  POSTED = 0,
  REQUESTED_PRESENT = 1,
  LATCH = 2,
  ACQUIRE = 3,
  FIRST_REFRESH_START = 4,
  LAST_REFRESH_START = 5,
  GPU_COMPOSITION_DONE = 6,
  DISPLAY_PRESENT = 7,
  DEQUEUE_READY = 8,
  RELEASE = 9,
  EVENT_COUNT = 10,
};

}  // namespace gui
}  // namespace android
}  // namespace aidl
namespace aidl {
namespace android {
namespace gui {
[[nodiscard]] static inline std::string toString(FrameEvent val) {
  switch(val) {
  case FrameEvent::POSTED:
    return "POSTED";
  case FrameEvent::REQUESTED_PRESENT:
    return "REQUESTED_PRESENT";
  case FrameEvent::LATCH:
    return "LATCH";
  case FrameEvent::ACQUIRE:
    return "ACQUIRE";
  case FrameEvent::FIRST_REFRESH_START:
    return "FIRST_REFRESH_START";
  case FrameEvent::LAST_REFRESH_START:
    return "LAST_REFRESH_START";
  case FrameEvent::GPU_COMPOSITION_DONE:
    return "GPU_COMPOSITION_DONE";
  case FrameEvent::DISPLAY_PRESENT:
    return "DISPLAY_PRESENT";
  case FrameEvent::DEQUEUE_READY:
    return "DEQUEUE_READY";
  case FrameEvent::RELEASE:
    return "RELEASE";
  case FrameEvent::EVENT_COUNT:
    return "EVENT_COUNT";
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
constexpr inline std::array<aidl::android::gui::FrameEvent, 11> enum_values<aidl::android::gui::FrameEvent> = {
  aidl::android::gui::FrameEvent::POSTED,
  aidl::android::gui::FrameEvent::REQUESTED_PRESENT,
  aidl::android::gui::FrameEvent::LATCH,
  aidl::android::gui::FrameEvent::ACQUIRE,
  aidl::android::gui::FrameEvent::FIRST_REFRESH_START,
  aidl::android::gui::FrameEvent::LAST_REFRESH_START,
  aidl::android::gui::FrameEvent::GPU_COMPOSITION_DONE,
  aidl::android::gui::FrameEvent::DISPLAY_PRESENT,
  aidl::android::gui::FrameEvent::DEQUEUE_READY,
  aidl::android::gui::FrameEvent::RELEASE,
  aidl::android::gui::FrameEvent::EVENT_COUNT,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
