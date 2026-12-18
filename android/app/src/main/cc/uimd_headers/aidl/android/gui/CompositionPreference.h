/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/CompositionPreference.aidl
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
class CompositionPreference {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t defaultDataspace = 0;
  int32_t defaultPixelFormat = 0;
  int32_t wideColorGamutDataspace = 0;
  int32_t wideColorGamutPixelFormat = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CompositionPreference& _rhs) const {
    return std::tie(defaultDataspace, defaultPixelFormat, wideColorGamutDataspace, wideColorGamutPixelFormat) == std::tie(_rhs.defaultDataspace, _rhs.defaultPixelFormat, _rhs.wideColorGamutDataspace, _rhs.wideColorGamutPixelFormat);
  }
  inline bool operator<(const CompositionPreference& _rhs) const {
    return std::tie(defaultDataspace, defaultPixelFormat, wideColorGamutDataspace, wideColorGamutPixelFormat) < std::tie(_rhs.defaultDataspace, _rhs.defaultPixelFormat, _rhs.wideColorGamutDataspace, _rhs.wideColorGamutPixelFormat);
  }
  inline bool operator!=(const CompositionPreference& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CompositionPreference& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CompositionPreference& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CompositionPreference& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CompositionPreference{";
    _aidl_os << "defaultDataspace: " << ::android::internal::ToString(defaultDataspace);
    _aidl_os << ", defaultPixelFormat: " << ::android::internal::ToString(defaultPixelFormat);
    _aidl_os << ", wideColorGamutDataspace: " << ::android::internal::ToString(wideColorGamutDataspace);
    _aidl_os << ", wideColorGamutPixelFormat: " << ::android::internal::ToString(wideColorGamutPixelFormat);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
