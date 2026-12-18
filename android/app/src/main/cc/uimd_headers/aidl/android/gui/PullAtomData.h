/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/PullAtomData.aidl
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
class PullAtomData {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::vector<uint8_t> data;
  bool success = false;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const PullAtomData& _rhs) const {
    return std::tie(data, success) == std::tie(_rhs.data, _rhs.success);
  }
  inline bool operator<(const PullAtomData& _rhs) const {
    return std::tie(data, success) < std::tie(_rhs.data, _rhs.success);
  }
  inline bool operator!=(const PullAtomData& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const PullAtomData& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const PullAtomData& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const PullAtomData& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "PullAtomData{";
    _aidl_os << "data: " << ::android::internal::ToString(data);
    _aidl_os << ", success: " << ::android::internal::ToString(success);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
