/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/DisplayMode.aidl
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
class DisplayMode {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t id = 0;
  ::aidl::android::gui::Size resolution;
  float xDpi = 0.000000f;
  float yDpi = 0.000000f;
  std::vector<int32_t> supportedHdrTypes;
  float peakRefreshRate = 0.000000f;
  float vsyncRate = 0.000000f;
  int64_t appVsyncOffset = 0L;
  int64_t sfVsyncOffset = 0L;
  int64_t presentationDeadline = 0L;
  int32_t group = -1;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const DisplayMode& _rhs) const {
    return std::tie(id, resolution, xDpi, yDpi, supportedHdrTypes, peakRefreshRate, vsyncRate, appVsyncOffset, sfVsyncOffset, presentationDeadline, group) == std::tie(_rhs.id, _rhs.resolution, _rhs.xDpi, _rhs.yDpi, _rhs.supportedHdrTypes, _rhs.peakRefreshRate, _rhs.vsyncRate, _rhs.appVsyncOffset, _rhs.sfVsyncOffset, _rhs.presentationDeadline, _rhs.group);
  }
  inline bool operator<(const DisplayMode& _rhs) const {
    return std::tie(id, resolution, xDpi, yDpi, supportedHdrTypes, peakRefreshRate, vsyncRate, appVsyncOffset, sfVsyncOffset, presentationDeadline, group) < std::tie(_rhs.id, _rhs.resolution, _rhs.xDpi, _rhs.yDpi, _rhs.supportedHdrTypes, _rhs.peakRefreshRate, _rhs.vsyncRate, _rhs.appVsyncOffset, _rhs.sfVsyncOffset, _rhs.presentationDeadline, _rhs.group);
  }
  inline bool operator!=(const DisplayMode& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const DisplayMode& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const DisplayMode& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const DisplayMode& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "DisplayMode{";
    _aidl_os << "id: " << ::android::internal::ToString(id);
    _aidl_os << ", resolution: " << ::android::internal::ToString(resolution);
    _aidl_os << ", xDpi: " << ::android::internal::ToString(xDpi);
    _aidl_os << ", yDpi: " << ::android::internal::ToString(yDpi);
    _aidl_os << ", supportedHdrTypes: " << ::android::internal::ToString(supportedHdrTypes);
    _aidl_os << ", peakRefreshRate: " << ::android::internal::ToString(peakRefreshRate);
    _aidl_os << ", vsyncRate: " << ::android::internal::ToString(vsyncRate);
    _aidl_os << ", appVsyncOffset: " << ::android::internal::ToString(appVsyncOffset);
    _aidl_os << ", sfVsyncOffset: " << ::android::internal::ToString(sfVsyncOffset);
    _aidl_os << ", presentationDeadline: " << ::android::internal::ToString(presentationDeadline);
    _aidl_os << ", group: " << ::android::internal::ToString(group);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
