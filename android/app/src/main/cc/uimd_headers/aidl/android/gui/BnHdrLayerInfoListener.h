/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/IHdrLayerInfoListener.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include "aidl/android/gui/IHdrLayerInfoListener.h"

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
class BnHdrLayerInfoListener : public ::ndk::BnCInterface<IHdrLayerInfoListener> {
public:
  BnHdrLayerInfoListener();
  virtual ~BnHdrLayerInfoListener();
protected:
  ::ndk::SpAIBinder createBinder() override;
private:
};
class IHdrLayerInfoListenerDelegator : public BnHdrLayerInfoListener {
public:
  explicit IHdrLayerInfoListenerDelegator(const std::shared_ptr<IHdrLayerInfoListener> &impl) : _impl(impl) {
  }

  ::ndk::ScopedAStatus onHdrLayerInfoChanged(int32_t in_numberOfHdrLayers, int32_t in_maxW, int32_t in_maxH, int32_t in_flags, float in_maxDesiredHdrSdrRatio) override {
    return _impl->onHdrLayerInfoChanged(in_numberOfHdrLayers, in_maxW, in_maxH, in_flags, in_maxDesiredHdrSdrRatio);
  }
protected:
private:
  std::shared_ptr<IHdrLayerInfoListener> _impl;
};

}  // namespace gui
}  // namespace android
}  // namespace aidl
