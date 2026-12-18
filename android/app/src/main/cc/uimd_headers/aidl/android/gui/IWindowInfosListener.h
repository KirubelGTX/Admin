/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/IWindowInfosListener.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include <cstdint>
#include <gui/WindowInfosUpdate.h>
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
class IWindowInfosListenerDelegator;

class IWindowInfosListener : public ::ndk::ICInterface {
public:
  typedef IWindowInfosListenerDelegator DefaultDelegator;
  static const char* descriptor;
  IWindowInfosListener();
  virtual ~IWindowInfosListener();

  static constexpr uint32_t TRANSACTION_onWindowInfosChanged = FIRST_CALL_TRANSACTION + 0;

  static std::shared_ptr<IWindowInfosListener> fromBinder(const ::ndk::SpAIBinder& binder);
  static binder_status_t writeToParcel(AParcel* parcel, const std::shared_ptr<IWindowInfosListener>& instance);
  static binder_status_t readFromParcel(const AParcel* parcel, std::shared_ptr<IWindowInfosListener>* instance);
  static bool setDefaultImpl(const std::shared_ptr<IWindowInfosListener>& impl);
  static const std::shared_ptr<IWindowInfosListener>& getDefaultImpl();
  virtual ::ndk::ScopedAStatus onWindowInfosChanged(const ::aidl::android::gui::WindowInfosUpdate& in_update) = 0;
private:
  static std::shared_ptr<IWindowInfosListener> default_impl;
};
class IWindowInfosListenerDefault : public IWindowInfosListener {
public:
  ::ndk::ScopedAStatus onWindowInfosChanged(const ::aidl::android::gui::WindowInfosUpdate& in_update) override;
  ::ndk::SpAIBinder asBinder() override;
  bool isRemote() override;
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
