/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/DynamicDisplayInfo.aidl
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
#include <aidl/android/gui/DisplayMode.h>
#include <aidl/android/gui/FrameRateCategoryRate.h>
#include <aidl/android/gui/HdrCapabilities.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::gui {
class DisplayMode;
class FrameRateCategoryRate;
class HdrCapabilities;
}  // namespace aidl::android::gui
namespace aidl {
namespace android {
namespace gui {
class DynamicDisplayInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::vector<::aidl::android::gui::DisplayMode> supportedDisplayModes;
  int32_t activeDisplayModeId = 0;
  float renderFrameRate = 0.000000f;
  std::vector<int32_t> supportedColorModes;
  int32_t activeColorMode = 0;
  ::aidl::android::gui::HdrCapabilities hdrCapabilities;
  bool autoLowLatencyModeSupported = false;
  bool gameContentTypeSupported = false;
  int32_t preferredBootDisplayMode = 0;
  bool hasArrSupport = false;
  ::aidl::android::gui::FrameRateCategoryRate frameRateCategoryRate;
  std::vector<float> supportedRefreshRates;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const DynamicDisplayInfo& _rhs) const {
    return std::tie(supportedDisplayModes, activeDisplayModeId, renderFrameRate, supportedColorModes, activeColorMode, hdrCapabilities, autoLowLatencyModeSupported, gameContentTypeSupported, preferredBootDisplayMode, hasArrSupport, frameRateCategoryRate, supportedRefreshRates) == std::tie(_rhs.supportedDisplayModes, _rhs.activeDisplayModeId, _rhs.renderFrameRate, _rhs.supportedColorModes, _rhs.activeColorMode, _rhs.hdrCapabilities, _rhs.autoLowLatencyModeSupported, _rhs.gameContentTypeSupported, _rhs.preferredBootDisplayMode, _rhs.hasArrSupport, _rhs.frameRateCategoryRate, _rhs.supportedRefreshRates);
  }
  inline bool operator<(const DynamicDisplayInfo& _rhs) const {
    return std::tie(supportedDisplayModes, activeDisplayModeId, renderFrameRate, supportedColorModes, activeColorMode, hdrCapabilities, autoLowLatencyModeSupported, gameContentTypeSupported, preferredBootDisplayMode, hasArrSupport, frameRateCategoryRate, supportedRefreshRates) < std::tie(_rhs.supportedDisplayModes, _rhs.activeDisplayModeId, _rhs.renderFrameRate, _rhs.supportedColorModes, _rhs.activeColorMode, _rhs.hdrCapabilities, _rhs.autoLowLatencyModeSupported, _rhs.gameContentTypeSupported, _rhs.preferredBootDisplayMode, _rhs.hasArrSupport, _rhs.frameRateCategoryRate, _rhs.supportedRefreshRates);
  }
  inline bool operator!=(const DynamicDisplayInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const DynamicDisplayInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const DynamicDisplayInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const DynamicDisplayInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "DynamicDisplayInfo{";
    _aidl_os << "supportedDisplayModes: " << ::android::internal::ToString(supportedDisplayModes);
    _aidl_os << ", activeDisplayModeId: " << ::android::internal::ToString(activeDisplayModeId);
    _aidl_os << ", renderFrameRate: " << ::android::internal::ToString(renderFrameRate);
    _aidl_os << ", supportedColorModes: " << ::android::internal::ToString(supportedColorModes);
    _aidl_os << ", activeColorMode: " << ::android::internal::ToString(activeColorMode);
    _aidl_os << ", hdrCapabilities: " << ::android::internal::ToString(hdrCapabilities);
    _aidl_os << ", autoLowLatencyModeSupported: " << ::android::internal::ToString(autoLowLatencyModeSupported);
    _aidl_os << ", gameContentTypeSupported: " << ::android::internal::ToString(gameContentTypeSupported);
    _aidl_os << ", preferredBootDisplayMode: " << ::android::internal::ToString(preferredBootDisplayMode);
    _aidl_os << ", hasArrSupport: " << ::android::internal::ToString(hasArrSupport);
    _aidl_os << ", frameRateCategoryRate: " << ::android::internal::ToString(frameRateCategoryRate);
    _aidl_os << ", supportedRefreshRates: " << ::android::internal::ToString(supportedRefreshRates);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
