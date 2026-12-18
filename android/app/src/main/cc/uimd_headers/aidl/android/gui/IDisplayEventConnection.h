/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/IDisplayEventConnection.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include <cstdint>
#include <gui/BitTube.h>
#include <gui/VsyncEventData.h>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <android/binder_interface_utils.h>
#include <aidl/android/gui/SchedulingPolicy.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::gui {
class SchedulingPolicy;
}  // namespace aidl::android::gui
namespace aidl {
namespace android {
namespace gui {
class IDisplayEventConnectionDelegator;

class IDisplayEventConnection : public ::ndk::ICInterface {
public:
  typedef IDisplayEventConnectionDelegator DefaultDelegator;
  static const char* descriptor;
  IDisplayEventConnection();
  virtual ~IDisplayEventConnection();

  static constexpr uint32_t TRANSACTION_stealReceiveChannel = FIRST_CALL_TRANSACTION + 0;
  static constexpr uint32_t TRANSACTION_setVsyncRate = FIRST_CALL_TRANSACTION + 1;
  static constexpr uint32_t TRANSACTION_requestNextVsync = FIRST_CALL_TRANSACTION + 2;
  static constexpr uint32_t TRANSACTION_getLatestVsyncEventData = FIRST_CALL_TRANSACTION + 3;
  static constexpr uint32_t TRANSACTION_getSchedulingPolicy = FIRST_CALL_TRANSACTION + 4;

  static std::shared_ptr<IDisplayEventConnection> fromBinder(const ::ndk::SpAIBinder& binder);
  static binder_status_t writeToParcel(AParcel* parcel, const std::shared_ptr<IDisplayEventConnection>& instance);
  static binder_status_t readFromParcel(const AParcel* parcel, std::shared_ptr<IDisplayEventConnection>* instance);
  static bool setDefaultImpl(const std::shared_ptr<IDisplayEventConnection>& impl);
  static const std::shared_ptr<IDisplayEventConnection>& getDefaultImpl();
  virtual ::ndk::ScopedAStatus stealReceiveChannel(::aidl::android::gui::BitTube* out_outChannel) = 0;
  virtual ::ndk::ScopedAStatus setVsyncRate(int32_t in_count) = 0;
  virtual ::ndk::ScopedAStatus requestNextVsync() = 0;
  virtual ::ndk::ScopedAStatus getLatestVsyncEventData(::aidl::android::gui::ParcelableVsyncEventData* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus getSchedulingPolicy(::aidl::android::gui::SchedulingPolicy* _aidl_return) = 0;
private:
  static std::shared_ptr<IDisplayEventConnection> default_impl;
};
class IDisplayEventConnectionDefault : public IDisplayEventConnection {
public:
  ::ndk::ScopedAStatus stealReceiveChannel(::aidl::android::gui::BitTube* out_outChannel) override;
  ::ndk::ScopedAStatus setVsyncRate(int32_t in_count) override;
  ::ndk::ScopedAStatus requestNextVsync() override;
  ::ndk::ScopedAStatus getLatestVsyncEventData(::aidl::android::gui::ParcelableVsyncEventData* _aidl_return) override;
  ::ndk::ScopedAStatus getSchedulingPolicy(::aidl::android::gui::SchedulingPolicy* _aidl_return) override;
  ::ndk::SpAIBinder asBinder() override;
  bool isRemote() override;
};
}  // namespace gui
}  // namespace android
}  // namespace aidl

namespace android::gui { using IDisplayEventConnection = ::aidl::android::gui::IDisplayEventConnection; }
