/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk --structured -I/home/Arch/aosp-native2/libs/gui -I/home/Arch/aosp-native2/libs/gui/aidl -I/home/Arch/aosp-native2/libs/input -I/home/Arch/hardware-interfaces/graphics/common/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/android/gui/IWindowInfosReportedListener.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include "aidl/android/gui/IWindowInfosReportedListener.h"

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
class BnWindowInfosReportedListener : public ::ndk::BnCInterface<IWindowInfosReportedListener> {
public:
  BnWindowInfosReportedListener();
  virtual ~BnWindowInfosReportedListener();
protected:
  ::ndk::SpAIBinder createBinder() override;
private:
};
class IWindowInfosReportedListenerDelegator : public BnWindowInfosReportedListener {
public:
  explicit IWindowInfosReportedListenerDelegator(const std::shared_ptr<IWindowInfosReportedListener> &impl) : _impl(impl) {
  }

  ::ndk::ScopedAStatus onWindowInfosReported() override {
    return _impl->onWindowInfosReported();
  }
protected:
private:
  std::shared_ptr<IWindowInfosReportedListener> _impl;
};

}  // namespace gui
}  // namespace android
}  // namespace aidl
