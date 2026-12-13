/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/IHdrConversionConstants.aidl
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
class IHdrConversionConstantsDelegator;

class IHdrConversionConstants : public ::ndk::ICInterface {
public:
  typedef IHdrConversionConstantsDelegator DefaultDelegator;
  static const char* descriptor;
  IHdrConversionConstants();
  virtual ~IHdrConversionConstants();

  enum : int32_t { HdrConversionModePassthrough = 1 };
  enum : int32_t { HdrConversionModeAuto = 2 };
  enum : int32_t { HdrConversionModeForce = 3 };

  static std::shared_ptr<IHdrConversionConstants> fromBinder(const ::ndk::SpAIBinder& binder);
  static binder_status_t writeToParcel(AParcel* parcel, const std::shared_ptr<IHdrConversionConstants>& instance);
  static binder_status_t readFromParcel(const AParcel* parcel, std::shared_ptr<IHdrConversionConstants>* instance);
  static bool setDefaultImpl(const std::shared_ptr<IHdrConversionConstants>& impl);
  static const std::shared_ptr<IHdrConversionConstants>& getDefaultImpl();
private:
  static std::shared_ptr<IHdrConversionConstants> default_impl;
};
class IHdrConversionConstantsDefault : public IHdrConversionConstants {
public:
  ::ndk::SpAIBinder asBinder() override;
  bool isRemote() override;
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
