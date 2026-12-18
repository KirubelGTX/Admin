/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/IActivePictureListener.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include "aidl/android/gui/IActivePictureListener.h"

#include <android/binder_ibinder.h>
#include <cassert>

#ifndef __BIONIC__
#ifndef __assert2
#define __assert2(a,b,c,d) ((void)0)
#endif
#endif

namespace aidl {
namespace android {
namespace gui {
class BnActivePictureListener : public ::ndk::BnCInterface<IActivePictureListener> {
public:
  BnActivePictureListener();
  virtual ~BnActivePictureListener();
protected:
  ::ndk::SpAIBinder createBinder() override;
private:
};
class IActivePictureListenerDelegator : public BnActivePictureListener {
public:
  explicit IActivePictureListenerDelegator(const std::shared_ptr<IActivePictureListener> &impl) : _impl(impl) {
  }

  ::ndk::ScopedAStatus onActivePicturesChanged(const std::vector<::aidl::android::gui::ActivePicture>& in_activePictures) override {
    return _impl->onActivePicturesChanged(in_activePictures);
  }
protected:
private:
  std::shared_ptr<IActivePictureListener> _impl;
};

}  // namespace gui
}  // namespace android
}  // namespace aidl
