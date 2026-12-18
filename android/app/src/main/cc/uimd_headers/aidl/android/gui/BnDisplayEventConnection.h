/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/IDisplayEventConnection.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include "aidl/android/gui/IDisplayEventConnection.h"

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
class BnDisplayEventConnection : public ::ndk::BnCInterface<IDisplayEventConnection> {
public:
  BnDisplayEventConnection();
  virtual ~BnDisplayEventConnection();
protected:
  ::ndk::SpAIBinder createBinder() override;
private:
};
class IDisplayEventConnectionDelegator : public BnDisplayEventConnection {
public:
  explicit IDisplayEventConnectionDelegator(const std::shared_ptr<IDisplayEventConnection> &impl) : _impl(impl) {
  }

  ::ndk::ScopedAStatus stealReceiveChannel(::aidl::android::gui::BitTube* out_outChannel) override {
    return _impl->stealReceiveChannel(out_outChannel);
  }
  ::ndk::ScopedAStatus setVsyncRate(int32_t in_count) override {
    return _impl->setVsyncRate(in_count);
  }
  ::ndk::ScopedAStatus requestNextVsync() override {
    return _impl->requestNextVsync();
  }
  ::ndk::ScopedAStatus getLatestVsyncEventData(::aidl::android::gui::ParcelableVsyncEventData* _aidl_return) override {
    return _impl->getLatestVsyncEventData(_aidl_return);
  }
  ::ndk::ScopedAStatus getSchedulingPolicy(::aidl::android::gui::SchedulingPolicy* _aidl_return) override {
    return _impl->getSchedulingPolicy(_aidl_return);
  }
protected:
private:
  std::shared_ptr<IDisplayEventConnection> _impl;
};

}  // namespace gui
}  // namespace android
}  // namespace aidl
