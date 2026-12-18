/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/StaticDisplayInfo.aidl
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
#include <aidl/android/gui/DeviceProductInfo.h>
#include <aidl/android/gui/DisplayConnectionType.h>
#include <aidl/android/gui/Rotation.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::gui {
class DeviceProductInfo;
}  // namespace aidl::android::gui
namespace aidl {
namespace android {
namespace gui {
class StaticDisplayInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::aidl::android::gui::DisplayConnectionType connectionType = ::aidl::android::gui::DisplayConnectionType::Internal;
  int32_t port = -1;
  float density = 0.000000f;
  bool secure = false;
  std::optional<::aidl::android::gui::DeviceProductInfo> deviceProductInfo;
  ::aidl::android::gui::Rotation installOrientation = ::aidl::android::gui::Rotation::Rotation0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const StaticDisplayInfo& _rhs) const {
    return std::tie(connectionType, port, density, secure, deviceProductInfo, installOrientation) == std::tie(_rhs.connectionType, _rhs.port, _rhs.density, _rhs.secure, _rhs.deviceProductInfo, _rhs.installOrientation);
  }
  inline bool operator<(const StaticDisplayInfo& _rhs) const {
    return std::tie(connectionType, port, density, secure, deviceProductInfo, installOrientation) < std::tie(_rhs.connectionType, _rhs.port, _rhs.density, _rhs.secure, _rhs.deviceProductInfo, _rhs.installOrientation);
  }
  inline bool operator!=(const StaticDisplayInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const StaticDisplayInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const StaticDisplayInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const StaticDisplayInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "StaticDisplayInfo{";
    _aidl_os << "connectionType: " << ::android::internal::ToString(connectionType);
    _aidl_os << ", port: " << ::android::internal::ToString(port);
    _aidl_os << ", density: " << ::android::internal::ToString(density);
    _aidl_os << ", secure: " << ::android::internal::ToString(secure);
    _aidl_os << ", deviceProductInfo: " << ::android::internal::ToString(deviceProductInfo);
    _aidl_os << ", installOrientation: " << ::android::internal::ToString(installOrientation);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
