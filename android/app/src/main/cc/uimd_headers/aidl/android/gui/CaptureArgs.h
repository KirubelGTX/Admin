/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/CaptureArgs.aidl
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
#include <aidl/android/gui/ARect.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::gui {
class ARect;
}  // namespace aidl::android::gui
namespace aidl {
namespace android {
namespace gui {
class CaptureArgs {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t pixelFormat = 1;
  ::aidl::android::gui::ARect sourceCrop;
  float frameScaleX = 1.000000f;
  float frameScaleY = 1.000000f;
  bool captureSecureLayers = false;
  int32_t uid = -1;
  int32_t dataspace = 0;
  bool allowProtected = false;
  bool grayscale = false;
  std::vector<::ndk::SpAIBinder> excludeHandles;
  bool hintForSeamlessTransition = false;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CaptureArgs& _rhs) const {
    return std::tie(pixelFormat, sourceCrop, frameScaleX, frameScaleY, captureSecureLayers, uid, dataspace, allowProtected, grayscale, excludeHandles, hintForSeamlessTransition) == std::tie(_rhs.pixelFormat, _rhs.sourceCrop, _rhs.frameScaleX, _rhs.frameScaleY, _rhs.captureSecureLayers, _rhs.uid, _rhs.dataspace, _rhs.allowProtected, _rhs.grayscale, _rhs.excludeHandles, _rhs.hintForSeamlessTransition);
  }
  inline bool operator<(const CaptureArgs& _rhs) const {
    return std::tie(pixelFormat, sourceCrop, frameScaleX, frameScaleY, captureSecureLayers, uid, dataspace, allowProtected, grayscale, excludeHandles, hintForSeamlessTransition) < std::tie(_rhs.pixelFormat, _rhs.sourceCrop, _rhs.frameScaleX, _rhs.frameScaleY, _rhs.captureSecureLayers, _rhs.uid, _rhs.dataspace, _rhs.allowProtected, _rhs.grayscale, _rhs.excludeHandles, _rhs.hintForSeamlessTransition);
  }
  inline bool operator!=(const CaptureArgs& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CaptureArgs& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CaptureArgs& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CaptureArgs& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  enum : int32_t { UNSET_UID = -1 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CaptureArgs{";
    _aidl_os << "pixelFormat: " << ::android::internal::ToString(pixelFormat);
    _aidl_os << ", sourceCrop: " << ::android::internal::ToString(sourceCrop);
    _aidl_os << ", frameScaleX: " << ::android::internal::ToString(frameScaleX);
    _aidl_os << ", frameScaleY: " << ::android::internal::ToString(frameScaleY);
    _aidl_os << ", captureSecureLayers: " << ::android::internal::ToString(captureSecureLayers);
    _aidl_os << ", uid: " << ::android::internal::ToString(uid);
    _aidl_os << ", dataspace: " << ::android::internal::ToString(dataspace);
    _aidl_os << ", allowProtected: " << ::android::internal::ToString(allowProtected);
    _aidl_os << ", grayscale: " << ::android::internal::ToString(grayscale);
    _aidl_os << ", excludeHandles: " << ::android::internal::ToString(excludeHandles);
    _aidl_os << ", hintForSeamlessTransition: " << ::android::internal::ToString(hintForSeamlessTransition);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
