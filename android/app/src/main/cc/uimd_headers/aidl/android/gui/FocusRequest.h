/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/35.0.0/aidl --lang=ndk --structured -I/home/Arch/aosp-native2/libs/gui -I/home/Arch/aosp-native2/libs/gui/aidl -I/home/Arch/aosp-native2/libs/input -I/home/Arch/hardware-interfaces/graphics/common/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/FocusRequest.aidl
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
class FocusRequest {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::ndk::SpAIBinder token;
  std::string windowName;
  int64_t timestamp = 0L;
  int32_t displayId = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const FocusRequest& _rhs) const {
    return std::tie(token, windowName, timestamp, displayId) == std::tie(_rhs.token, _rhs.windowName, _rhs.timestamp, _rhs.displayId);
  }
  inline bool operator<(const FocusRequest& _rhs) const {
    return std::tie(token, windowName, timestamp, displayId) < std::tie(_rhs.token, _rhs.windowName, _rhs.timestamp, _rhs.displayId);
  }
  inline bool operator!=(const FocusRequest& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const FocusRequest& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const FocusRequest& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const FocusRequest& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "FocusRequest{";
    _aidl_os << "token: " << ::android::internal::ToString(token);
    _aidl_os << ", windowName: " << ::android::internal::ToString(windowName);
    _aidl_os << ", timestamp: " << ::android::internal::ToString(timestamp);
    _aidl_os << ", displayId: " << ::android::internal::ToString(displayId);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
