/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/35.0.0/aidl --lang=ndk --structured -I. -I/home/Arch/aosp-native2/libs/gui/aidl -I/home/Arch/aosp-native2/libs/input -I/home/Arch/hardware-interfaces/graphics/common/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/BorderSettings.aidl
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
class BorderSettings {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  float strokeWidth = 0.000000f;
  int32_t color = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const BorderSettings& _rhs) const {
    return std::tie(strokeWidth, color) == std::tie(_rhs.strokeWidth, _rhs.color);
  }
  inline bool operator<(const BorderSettings& _rhs) const {
    return std::tie(strokeWidth, color) < std::tie(_rhs.strokeWidth, _rhs.color);
  }
  inline bool operator!=(const BorderSettings& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const BorderSettings& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const BorderSettings& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const BorderSettings& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "BorderSettings{";
    _aidl_os << "strokeWidth: " << ::android::internal::ToString(strokeWidth);
    _aidl_os << ", color: " << ::android::internal::ToString(color);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
