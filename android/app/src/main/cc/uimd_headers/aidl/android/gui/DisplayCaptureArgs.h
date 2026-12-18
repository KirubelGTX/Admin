/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/DisplayCaptureArgs.aidl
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
#include <aidl/android/gui/CaptureArgs.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::gui {
class CaptureArgs;
}  // namespace aidl::android::gui
namespace aidl {
namespace android {
namespace gui {
class DisplayCaptureArgs {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::aidl::android::gui::CaptureArgs captureArgs;
  ::ndk::SpAIBinder displayToken;
  int32_t width = 0;
  int32_t height = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const DisplayCaptureArgs& _rhs) const {
    return std::tie(captureArgs, displayToken, width, height) == std::tie(_rhs.captureArgs, _rhs.displayToken, _rhs.width, _rhs.height);
  }
  inline bool operator<(const DisplayCaptureArgs& _rhs) const {
    return std::tie(captureArgs, displayToken, width, height) < std::tie(_rhs.captureArgs, _rhs.displayToken, _rhs.width, _rhs.height);
  }
  inline bool operator!=(const DisplayCaptureArgs& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const DisplayCaptureArgs& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const DisplayCaptureArgs& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const DisplayCaptureArgs& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "DisplayCaptureArgs{";
    _aidl_os << "captureArgs: " << ::android::internal::ToString(captureArgs);
    _aidl_os << ", displayToken: " << ::android::internal::ToString(displayToken);
    _aidl_os << ", width: " << ::android::internal::ToString(width);
    _aidl_os << ", height: " << ::android::internal::ToString(height);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
