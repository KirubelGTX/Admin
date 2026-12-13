/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/IHdrLayerInfoListener.aidl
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
class IHdrLayerInfoListenerDelegator;

class IHdrLayerInfoListener : public ::ndk::ICInterface {
public:
  typedef IHdrLayerInfoListenerDelegator DefaultDelegator;
  static const char* descriptor;
  IHdrLayerInfoListener();
  virtual ~IHdrLayerInfoListener();

  static constexpr uint32_t TRANSACTION_onHdrLayerInfoChanged = FIRST_CALL_TRANSACTION + 0;

  static std::shared_ptr<IHdrLayerInfoListener> fromBinder(const ::ndk::SpAIBinder& binder);
  static binder_status_t writeToParcel(AParcel* parcel, const std::shared_ptr<IHdrLayerInfoListener>& instance);
  static binder_status_t readFromParcel(const AParcel* parcel, std::shared_ptr<IHdrLayerInfoListener>* instance);
  static bool setDefaultImpl(const std::shared_ptr<IHdrLayerInfoListener>& impl);
  static const std::shared_ptr<IHdrLayerInfoListener>& getDefaultImpl();
  virtual ::ndk::ScopedAStatus onHdrLayerInfoChanged(int32_t in_numberOfHdrLayers, int32_t in_maxW, int32_t in_maxH, int32_t in_flags, float in_maxDesiredHdrSdrRatio) = 0;
private:
  static std::shared_ptr<IHdrLayerInfoListener> default_impl;
};
class IHdrLayerInfoListenerDefault : public IHdrLayerInfoListener {
public:
  ::ndk::ScopedAStatus onHdrLayerInfoChanged(int32_t in_numberOfHdrLayers, int32_t in_maxW, int32_t in_maxH, int32_t in_flags, float in_maxDesiredHdrSdrRatio) override;
  ::ndk::SpAIBinder asBinder() override;
  bool isRemote() override;
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
