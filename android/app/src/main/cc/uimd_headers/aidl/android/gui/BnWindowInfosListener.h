/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/IWindowInfosListener.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include "aidl/android/gui/IWindowInfosListener.h"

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
class BnWindowInfosListener : public ::ndk::BnCInterface<IWindowInfosListener> {
public:
  BnWindowInfosListener();
  virtual ~BnWindowInfosListener();
protected:
  ::ndk::SpAIBinder createBinder() override;
private:
};
class IWindowInfosListenerDelegator : public BnWindowInfosListener {
public:
  explicit IWindowInfosListenerDelegator(const std::shared_ptr<IWindowInfosListener> &impl) : _impl(impl) {
  }

  ::ndk::ScopedAStatus onWindowInfosChanged(const ::aidl::android::gui::WindowInfosUpdate& in_update) override {
    return _impl->onWindowInfosChanged(in_update);
  }
protected:
private:
  std::shared_ptr<IWindowInfosListener> _impl;
};

}  // namespace gui
}  // namespace android
}  // namespace aidl
