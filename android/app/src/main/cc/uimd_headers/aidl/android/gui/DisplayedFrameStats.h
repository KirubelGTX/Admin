/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/DisplayedFrameStats.aidl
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
class DisplayedFrameStats {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int64_t numFrames = 0L;
  std::vector<int64_t> component_0_sample;
  std::vector<int64_t> component_1_sample;
  std::vector<int64_t> component_2_sample;
  std::vector<int64_t> component_3_sample;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const DisplayedFrameStats& _rhs) const {
    return std::tie(numFrames, component_0_sample, component_1_sample, component_2_sample, component_3_sample) == std::tie(_rhs.numFrames, _rhs.component_0_sample, _rhs.component_1_sample, _rhs.component_2_sample, _rhs.component_3_sample);
  }
  inline bool operator<(const DisplayedFrameStats& _rhs) const {
    return std::tie(numFrames, component_0_sample, component_1_sample, component_2_sample, component_3_sample) < std::tie(_rhs.numFrames, _rhs.component_0_sample, _rhs.component_1_sample, _rhs.component_2_sample, _rhs.component_3_sample);
  }
  inline bool operator!=(const DisplayedFrameStats& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const DisplayedFrameStats& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const DisplayedFrameStats& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const DisplayedFrameStats& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "DisplayedFrameStats{";
    _aidl_os << "numFrames: " << ::android::internal::ToString(numFrames);
    _aidl_os << ", component_0_sample: " << ::android::internal::ToString(component_0_sample);
    _aidl_os << ", component_1_sample: " << ::android::internal::ToString(component_1_sample);
    _aidl_os << ", component_2_sample: " << ::android::internal::ToString(component_2_sample);
    _aidl_os << ", component_3_sample: " << ::android::internal::ToString(component_3_sample);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
