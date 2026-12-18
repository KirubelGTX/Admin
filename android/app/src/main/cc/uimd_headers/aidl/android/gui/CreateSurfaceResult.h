/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/CreateSurfaceResult.aidl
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
class CreateSurfaceResult {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::ndk::SpAIBinder handle;
  int32_t layerId = 0;
  std::string layerName;
  int32_t transformHint = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CreateSurfaceResult& _rhs) const {
    return std::tie(handle, layerId, layerName, transformHint) == std::tie(_rhs.handle, _rhs.layerId, _rhs.layerName, _rhs.transformHint);
  }
  inline bool operator<(const CreateSurfaceResult& _rhs) const {
    return std::tie(handle, layerId, layerName, transformHint) < std::tie(_rhs.handle, _rhs.layerId, _rhs.layerName, _rhs.transformHint);
  }
  inline bool operator!=(const CreateSurfaceResult& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CreateSurfaceResult& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CreateSurfaceResult& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CreateSurfaceResult& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CreateSurfaceResult{";
    _aidl_os << "handle: " << ::android::internal::ToString(handle);
    _aidl_os << ", layerId: " << ::android::internal::ToString(layerId);
    _aidl_os << ", layerName: " << ::android::internal::ToString(layerName);
    _aidl_os << ", transformHint: " << ::android::internal::ToString(transformHint);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
