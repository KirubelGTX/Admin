/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/IScreenCaptureListener.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include <cstdint>
#include <gui/ScreenCaptureResults.h>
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
class IScreenCaptureListenerDelegator;

class IScreenCaptureListener : public ::ndk::ICInterface {
public:
  typedef IScreenCaptureListenerDelegator DefaultDelegator;
  static const char* descriptor;
  IScreenCaptureListener();
  virtual ~IScreenCaptureListener();

  static constexpr uint32_t TRANSACTION_onScreenCaptureCompleted = FIRST_CALL_TRANSACTION + 0;

  static std::shared_ptr<IScreenCaptureListener> fromBinder(const ::ndk::SpAIBinder& binder);
  static binder_status_t writeToParcel(AParcel* parcel, const std::shared_ptr<IScreenCaptureListener>& instance);
  static binder_status_t readFromParcel(const AParcel* parcel, std::shared_ptr<IScreenCaptureListener>* instance);
  static bool setDefaultImpl(const std::shared_ptr<IScreenCaptureListener>& impl);
  static const std::shared_ptr<IScreenCaptureListener>& getDefaultImpl();
  virtual ::ndk::ScopedAStatus onScreenCaptureCompleted(const ::aidl::android::gui::ScreenCaptureResults& in_captureResults) = 0;
private:
  static std::shared_ptr<IScreenCaptureListener> default_impl;
};
class IScreenCaptureListenerDefault : public IScreenCaptureListener {
public:
  ::ndk::ScopedAStatus onScreenCaptureCompleted(const ::aidl::android::gui::ScreenCaptureResults& in_captureResults) override;
  ::ndk::SpAIBinder asBinder() override;
  bool isRemote() override;
};
}  // namespace gui
}  // namespace android
}  // namespace aidl

namespace android::gui { using IScreenCaptureListener = ::aidl::android::gui::IScreenCaptureListener; }
