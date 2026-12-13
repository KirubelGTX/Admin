/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/FrameStats.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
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
class FrameStats {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int64_t refreshPeriodNano = 0L;
  std::vector<int64_t> desiredPresentTimesNano;
  std::vector<int64_t> actualPresentTimesNano;
  std::vector<int64_t> frameReadyTimesNano;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const FrameStats& _rhs) const {
    return std::tie(refreshPeriodNano, desiredPresentTimesNano, actualPresentTimesNano, frameReadyTimesNano) == std::tie(_rhs.refreshPeriodNano, _rhs.desiredPresentTimesNano, _rhs.actualPresentTimesNano, _rhs.frameReadyTimesNano);
  }
  inline bool operator<(const FrameStats& _rhs) const {
    return std::tie(refreshPeriodNano, desiredPresentTimesNano, actualPresentTimesNano, frameReadyTimesNano) < std::tie(_rhs.refreshPeriodNano, _rhs.desiredPresentTimesNano, _rhs.actualPresentTimesNano, _rhs.frameReadyTimesNano);
  }
  inline bool operator!=(const FrameStats& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const FrameStats& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const FrameStats& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const FrameStats& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "FrameStats{";
    _aidl_os << "refreshPeriodNano: " << ::android::internal::ToString(refreshPeriodNano);
    _aidl_os << ", desiredPresentTimesNano: " << ::android::internal::ToString(desiredPresentTimesNano);
    _aidl_os << ", actualPresentTimesNano: " << ::android::internal::ToString(actualPresentTimesNano);
    _aidl_os << ", frameReadyTimesNano: " << ::android::internal::ToString(frameReadyTimesNano);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
