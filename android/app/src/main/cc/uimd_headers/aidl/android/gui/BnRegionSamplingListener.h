/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/IRegionSamplingListener.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include "aidl/android/gui/IRegionSamplingListener.h"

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
class BnRegionSamplingListener : public ::ndk::BnCInterface<IRegionSamplingListener> {
public:
  BnRegionSamplingListener();
  virtual ~BnRegionSamplingListener();
protected:
  ::ndk::SpAIBinder createBinder() override;
private:
};
class IRegionSamplingListenerDelegator : public BnRegionSamplingListener {
public:
  explicit IRegionSamplingListenerDelegator(const std::shared_ptr<IRegionSamplingListener> &impl) : _impl(impl) {
  }

  ::ndk::ScopedAStatus onSampleCollected(float in_medianLuma) override {
    return _impl->onSampleCollected(in_medianLuma);
  }
protected:
private:
  std::shared_ptr<IRegionSamplingListener> _impl;
};

}  // namespace gui
}  // namespace android
}  // namespace aidl
