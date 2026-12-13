/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk --structured -I/home/Arch/aosp-native2/libs/gui -I/home/Arch/aosp-native2/libs/gui/aidl -I/home/Arch/aosp-native2/libs/input -I/home/Arch/hardware-interfaces/graphics/common/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/android/gui/IWindowInfosReportedListener.aidl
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
class IWindowInfosReportedListenerDelegator;

class IWindowInfosReportedListener : public ::ndk::ICInterface {
public:
  typedef IWindowInfosReportedListenerDelegator DefaultDelegator;
  static const char* descriptor;
  IWindowInfosReportedListener();
  virtual ~IWindowInfosReportedListener();

  static constexpr uint32_t TRANSACTION_onWindowInfosReported = FIRST_CALL_TRANSACTION + 0;

  static std::shared_ptr<IWindowInfosReportedListener> fromBinder(const ::ndk::SpAIBinder& binder);
  static binder_status_t writeToParcel(AParcel* parcel, const std::shared_ptr<IWindowInfosReportedListener>& instance);
  static binder_status_t readFromParcel(const AParcel* parcel, std::shared_ptr<IWindowInfosReportedListener>* instance);
  static bool setDefaultImpl(const std::shared_ptr<IWindowInfosReportedListener>& impl);
  static const std::shared_ptr<IWindowInfosReportedListener>& getDefaultImpl();
  virtual ::ndk::ScopedAStatus onWindowInfosReported() = 0;
private:
  static std::shared_ptr<IWindowInfosReportedListener> default_impl;
};
class IWindowInfosReportedListenerDefault : public IWindowInfosReportedListener {
public:
  ::ndk::ScopedAStatus onWindowInfosReported() override;
  ::ndk::SpAIBinder asBinder() override;
  bool isRemote() override;
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
