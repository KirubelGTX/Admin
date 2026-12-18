/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/HdrCapabilities.aidl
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
class HdrCapabilities {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::vector<int32_t> supportedHdrTypes;
  float maxLuminance = 0.000000f;
  float maxAverageLuminance = 0.000000f;
  float minLuminance = 0.000000f;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const HdrCapabilities& _rhs) const {
    return std::tie(supportedHdrTypes, maxLuminance, maxAverageLuminance, minLuminance) == std::tie(_rhs.supportedHdrTypes, _rhs.maxLuminance, _rhs.maxAverageLuminance, _rhs.minLuminance);
  }
  inline bool operator<(const HdrCapabilities& _rhs) const {
    return std::tie(supportedHdrTypes, maxLuminance, maxAverageLuminance, minLuminance) < std::tie(_rhs.supportedHdrTypes, _rhs.maxLuminance, _rhs.maxAverageLuminance, _rhs.minLuminance);
  }
  inline bool operator!=(const HdrCapabilities& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const HdrCapabilities& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const HdrCapabilities& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const HdrCapabilities& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "HdrCapabilities{";
    _aidl_os << "supportedHdrTypes: " << ::android::internal::ToString(supportedHdrTypes);
    _aidl_os << ", maxLuminance: " << ::android::internal::ToString(maxLuminance);
    _aidl_os << ", maxAverageLuminance: " << ::android::internal::ToString(maxAverageLuminance);
    _aidl_os << ", minLuminance: " << ::android::internal::ToString(minLuminance);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
