/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/DisplayState.aidl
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
#include <aidl/android/gui/Rotation.h>
#include <aidl/android/gui/Size.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::gui {
class Size;
}  // namespace aidl::android::gui
namespace aidl {
namespace android {
namespace gui {
class DisplayState {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t layerStack = 0;
  ::aidl::android::gui::Rotation orientation = ::aidl::android::gui::Rotation::Rotation0;
  ::aidl::android::gui::Size layerStackSpaceRect;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const DisplayState& _rhs) const {
    return std::tie(layerStack, orientation, layerStackSpaceRect) == std::tie(_rhs.layerStack, _rhs.orientation, _rhs.layerStackSpaceRect);
  }
  inline bool operator<(const DisplayState& _rhs) const {
    return std::tie(layerStack, orientation, layerStackSpaceRect) < std::tie(_rhs.layerStack, _rhs.orientation, _rhs.layerStackSpaceRect);
  }
  inline bool operator!=(const DisplayState& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const DisplayState& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const DisplayState& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const DisplayState& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "DisplayState{";
    _aidl_os << "layerStack: " << ::android::internal::ToString(layerStack);
    _aidl_os << ", orientation: " << ::android::internal::ToString(orientation);
    _aidl_os << ", layerStackSpaceRect: " << ::android::internal::ToString(layerStackSpaceRect);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
