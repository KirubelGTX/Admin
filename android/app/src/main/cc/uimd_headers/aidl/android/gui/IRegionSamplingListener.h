/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/IRegionSamplingListener.aidl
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
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace gui {
class IRegionSamplingListenerDelegator;

class IRegionSamplingListener : public ::ndk::ICInterface {
public:
  typedef IRegionSamplingListenerDelegator DefaultDelegator;
  static const char* descriptor;
  IRegionSamplingListener();
  virtual ~IRegionSamplingListener();

  static constexpr uint32_t TRANSACTION_onSampleCollected = FIRST_CALL_TRANSACTION + 0;

  static std::shared_ptr<IRegionSamplingListener> fromBinder(const ::ndk::SpAIBinder& binder);
  static binder_status_t writeToParcel(AParcel* parcel, const std::shared_ptr<IRegionSamplingListener>& instance);
  static binder_status_t readFromParcel(const AParcel* parcel, std::shared_ptr<IRegionSamplingListener>* instance);
  static bool setDefaultImpl(const std::shared_ptr<IRegionSamplingListener>& impl);
  static const std::shared_ptr<IRegionSamplingListener>& getDefaultImpl();
  virtual ::ndk::ScopedAStatus onSampleCollected(float in_medianLuma) = 0;
private:
  static std::shared_ptr<IRegionSamplingListener> default_impl;
};
class IRegionSamplingListenerDefault : public IRegionSamplingListener {
public:
  ::ndk::ScopedAStatus onSampleCollected(float in_medianLuma) override;
  ::ndk::SpAIBinder asBinder() override;
  bool isRemote() override;
};
}  // namespace gui
}  // namespace android
}  // namespace aidl

namespace android::gui { using IRegionSamplingListener = ::aidl::android::gui::IRegionSamplingListener; }
