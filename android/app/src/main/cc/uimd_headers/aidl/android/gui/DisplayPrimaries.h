/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/DisplayPrimaries.aidl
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
#include <aidl/android/gui/DisplayPrimaries.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace gui {
class DisplayPrimaries {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  class CieXyz {
  public:
    typedef std::false_type fixed_size;
    static const char* descriptor;

    float X = 0.000000f;
    float Y = 0.000000f;
    float Z = 0.000000f;

    binder_status_t readFromParcel(const AParcel* parcel);
    binder_status_t writeToParcel(AParcel* parcel) const;

    inline bool operator==(const CieXyz& _rhs) const {
      return std::tie(X, Y, Z) == std::tie(_rhs.X, _rhs.Y, _rhs.Z);
    }
    inline bool operator<(const CieXyz& _rhs) const {
      return std::tie(X, Y, Z) < std::tie(_rhs.X, _rhs.Y, _rhs.Z);
    }
    inline bool operator!=(const CieXyz& _rhs) const {
      return !(*this == _rhs);
    }
    inline bool operator>(const CieXyz& _rhs) const {
      return _rhs < *this;
    }
    inline bool operator>=(const CieXyz& _rhs) const {
      return !(*this < _rhs);
    }
    inline bool operator<=(const CieXyz& _rhs) const {
      return !(_rhs < *this);
    }

    static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
    inline std::string toString() const {
      std::ostringstream _aidl_os;
      _aidl_os << "CieXyz{";
      _aidl_os << "X: " << ::android::internal::ToString(X);
      _aidl_os << ", Y: " << ::android::internal::ToString(Y);
      _aidl_os << ", Z: " << ::android::internal::ToString(Z);
      _aidl_os << "}";
      return _aidl_os.str();
    }
  };
  ::aidl::android::gui::DisplayPrimaries::CieXyz red;
  ::aidl::android::gui::DisplayPrimaries::CieXyz green;
  ::aidl::android::gui::DisplayPrimaries::CieXyz blue;
  ::aidl::android::gui::DisplayPrimaries::CieXyz white;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const DisplayPrimaries& _rhs) const {
    return std::tie(red, green, blue, white) == std::tie(_rhs.red, _rhs.green, _rhs.blue, _rhs.white);
  }
  inline bool operator<(const DisplayPrimaries& _rhs) const {
    return std::tie(red, green, blue, white) < std::tie(_rhs.red, _rhs.green, _rhs.blue, _rhs.white);
  }
  inline bool operator!=(const DisplayPrimaries& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const DisplayPrimaries& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const DisplayPrimaries& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const DisplayPrimaries& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "DisplayPrimaries{";
    _aidl_os << "red: " << ::android::internal::ToString(red);
    _aidl_os << ", green: " << ::android::internal::ToString(green);
    _aidl_os << ", blue: " << ::android::internal::ToString(blue);
    _aidl_os << ", white: " << ::android::internal::ToString(white);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
