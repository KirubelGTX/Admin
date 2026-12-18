/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/SchedulingPolicy.aidl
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
class SchedulingPolicy {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t policy = 0;
  int32_t priority = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const SchedulingPolicy& _rhs) const {
    return std::tie(policy, priority) == std::tie(_rhs.policy, _rhs.priority);
  }
  inline bool operator<(const SchedulingPolicy& _rhs) const {
    return std::tie(policy, priority) < std::tie(_rhs.policy, _rhs.priority);
  }
  inline bool operator!=(const SchedulingPolicy& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const SchedulingPolicy& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const SchedulingPolicy& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const SchedulingPolicy& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "SchedulingPolicy{";
    _aidl_os << "policy: " << ::android::internal::ToString(policy);
    _aidl_os << ", priority: " << ::android::internal::ToString(priority);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
