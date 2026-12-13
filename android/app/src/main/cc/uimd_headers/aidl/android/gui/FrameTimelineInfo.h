/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/35.0.0/aidl --lang=ndk --structured -I. -I/home/Arch/aosp-native2/libs/gui/aidl -I/home/Arch/aosp-native2/libs/input -I/home/Arch/hardware-interfaces/graphics/common/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/FrameTimelineInfo.aidl
 */
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <android/binder_interface_utils.h>
#include <android/binder_parcelable_utils.h>
#include <android/binder_to_string.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace gui {
class FrameTimelineInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int64_t vsyncId = -1L;
  int32_t inputEventId = 0;
  int64_t startTimeNanos = 0L;
  bool useForRefreshRateSelection = false;
  int64_t skippedFrameVsyncId = -1L;
  int64_t skippedFrameStartTimeNanos = 0L;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const FrameTimelineInfo& _rhs) const {
    return std::tie(vsyncId, inputEventId, startTimeNanos, useForRefreshRateSelection, skippedFrameVsyncId, skippedFrameStartTimeNanos) == std::tie(_rhs.vsyncId, _rhs.inputEventId, _rhs.startTimeNanos, _rhs.useForRefreshRateSelection, _rhs.skippedFrameVsyncId, _rhs.skippedFrameStartTimeNanos);
  }
  inline bool operator<(const FrameTimelineInfo& _rhs) const {
    return std::tie(vsyncId, inputEventId, startTimeNanos, useForRefreshRateSelection, skippedFrameVsyncId, skippedFrameStartTimeNanos) < std::tie(_rhs.vsyncId, _rhs.inputEventId, _rhs.startTimeNanos, _rhs.useForRefreshRateSelection, _rhs.skippedFrameVsyncId, _rhs.skippedFrameStartTimeNanos);
  }
  inline bool operator!=(const FrameTimelineInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const FrameTimelineInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const FrameTimelineInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const FrameTimelineInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  enum : int64_t { INVALID_VSYNC_ID = -1L };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "FrameTimelineInfo{";
    _aidl_os << "vsyncId: " << ::android::internal::ToString(vsyncId);
    _aidl_os << ", inputEventId: " << ::android::internal::ToString(inputEventId);
    _aidl_os << ", startTimeNanos: " << ::android::internal::ToString(startTimeNanos);
    _aidl_os << ", useForRefreshRateSelection: " << ::android::internal::ToString(useForRefreshRateSelection);
    _aidl_os << ", skippedFrameVsyncId: " << ::android::internal::ToString(skippedFrameVsyncId);
    _aidl_os << ", skippedFrameStartTimeNanos: " << ::android::internal::ToString(skippedFrameStartTimeNanos);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl

namespace android::gui { using FrameTimelineInfo = ::aidl::android::gui::FrameTimelineInfo; }
