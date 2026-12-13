/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/Color.aidl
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
class Color {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  float r = 0.000000f;
  float g = 0.000000f;
  float b = 0.000000f;
  float a = 0.000000f;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const Color& _rhs) const {
    return std::tie(r, g, b, a) == std::tie(_rhs.r, _rhs.g, _rhs.b, _rhs.a);
  }
  inline bool operator<(const Color& _rhs) const {
    return std::tie(r, g, b, a) < std::tie(_rhs.r, _rhs.g, _rhs.b, _rhs.a);
  }
  inline bool operator!=(const Color& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const Color& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const Color& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const Color& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "Color{";
    _aidl_os << "r: " << ::android::internal::ToString(r);
    _aidl_os << ", g: " << ::android::internal::ToString(g);
    _aidl_os << ", b: " << ::android::internal::ToString(b);
    _aidl_os << ", a: " << ::android::internal::ToString(a);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
