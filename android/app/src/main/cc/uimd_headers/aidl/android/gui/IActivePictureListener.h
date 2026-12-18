/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/IActivePictureListener.aidl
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
#include <aidl/android/gui/ActivePicture.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::gui {
class ActivePicture;
}  // namespace aidl::android::gui
namespace aidl {
namespace android {
namespace gui {
class IActivePictureListenerDelegator;

class IActivePictureListener : public ::ndk::ICInterface {
public:
  typedef IActivePictureListenerDelegator DefaultDelegator;
  static const char* descriptor;
  IActivePictureListener();
  virtual ~IActivePictureListener();

  static constexpr uint32_t TRANSACTION_onActivePicturesChanged = FIRST_CALL_TRANSACTION + 0;

  static std::shared_ptr<IActivePictureListener> fromBinder(const ::ndk::SpAIBinder& binder);
  static binder_status_t writeToParcel(AParcel* parcel, const std::shared_ptr<IActivePictureListener>& instance);
  static binder_status_t readFromParcel(const AParcel* parcel, std::shared_ptr<IActivePictureListener>* instance);
  static bool setDefaultImpl(const std::shared_ptr<IActivePictureListener>& impl);
  static const std::shared_ptr<IActivePictureListener>& getDefaultImpl();
  virtual ::ndk::ScopedAStatus onActivePicturesChanged(const std::vector<::aidl::android::gui::ActivePicture>& in_activePictures) = 0;
private:
  static std::shared_ptr<IActivePictureListener> default_impl;
};
class IActivePictureListenerDefault : public IActivePictureListener {
public:
  ::ndk::ScopedAStatus onActivePicturesChanged(const std::vector<::aidl::android::gui::ActivePicture>& in_activePictures) override;
  ::ndk::SpAIBinder asBinder() override;
  bool isRemote() override;
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
