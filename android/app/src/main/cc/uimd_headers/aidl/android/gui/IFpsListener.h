/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/IFpsListener.aidl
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
class IFpsListenerDelegator;

class IFpsListener : public ::ndk::ICInterface {
public:
  typedef IFpsListenerDelegator DefaultDelegator;
  static const char* descriptor;
  IFpsListener();
  virtual ~IFpsListener();

  static constexpr uint32_t TRANSACTION_onFpsReported = FIRST_CALL_TRANSACTION + 0;

  static std::shared_ptr<IFpsListener> fromBinder(const ::ndk::SpAIBinder& binder);
  static binder_status_t writeToParcel(AParcel* parcel, const std::shared_ptr<IFpsListener>& instance);
  static binder_status_t readFromParcel(const AParcel* parcel, std::shared_ptr<IFpsListener>* instance);
  static bool setDefaultImpl(const std::shared_ptr<IFpsListener>& impl);
  static const std::shared_ptr<IFpsListener>& getDefaultImpl();
  virtual ::ndk::ScopedAStatus onFpsReported(float in_fps) = 0;
private:
  static std::shared_ptr<IFpsListener> default_impl;
};
class IFpsListenerDefault : public IFpsListener {
public:
  ::ndk::ScopedAStatus onFpsReported(float in_fps) override;
  ::ndk::SpAIBinder asBinder() override;
  bool isRemote() override;
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
