/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/DisplayBrightness.aidl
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
class DisplayBrightness {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  float sdrWhitePoint = 0.000000f;
  float sdrWhitePointNits = -1.000000f;
  float displayBrightness = 0.000000f;
  float displayBrightnessNits = -1.000000f;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const DisplayBrightness& _rhs) const {
    return std::tie(sdrWhitePoint, sdrWhitePointNits, displayBrightness, displayBrightnessNits) == std::tie(_rhs.sdrWhitePoint, _rhs.sdrWhitePointNits, _rhs.displayBrightness, _rhs.displayBrightnessNits);
  }
  inline bool operator<(const DisplayBrightness& _rhs) const {
    return std::tie(sdrWhitePoint, sdrWhitePointNits, displayBrightness, displayBrightnessNits) < std::tie(_rhs.sdrWhitePoint, _rhs.sdrWhitePointNits, _rhs.displayBrightness, _rhs.displayBrightnessNits);
  }
  inline bool operator!=(const DisplayBrightness& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const DisplayBrightness& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const DisplayBrightness& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const DisplayBrightness& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "DisplayBrightness{";
    _aidl_os << "sdrWhitePoint: " << ::android::internal::ToString(sdrWhitePoint);
    _aidl_os << ", sdrWhitePointNits: " << ::android::internal::ToString(sdrWhitePointNits);
    _aidl_os << ", displayBrightness: " << ::android::internal::ToString(displayBrightness);
    _aidl_os << ", displayBrightnessNits: " << ::android::internal::ToString(displayBrightnessNits);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
