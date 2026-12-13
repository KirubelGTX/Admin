/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/IWindowInfosPublisher.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include "aidl/android/gui/IWindowInfosPublisher.h"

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
class BnWindowInfosPublisher : public ::ndk::BnCInterface<IWindowInfosPublisher> {
public:
  BnWindowInfosPublisher();
  virtual ~BnWindowInfosPublisher();
protected:
  ::ndk::SpAIBinder createBinder() override;
private:
};
class IWindowInfosPublisherDelegator : public BnWindowInfosPublisher {
public:
  explicit IWindowInfosPublisherDelegator(const std::shared_ptr<IWindowInfosPublisher> &impl) : _impl(impl) {
  }

  ::ndk::ScopedAStatus ackWindowInfosReceived(int64_t in_vsyncId, int64_t in_listenerId) override {
    return _impl->ackWindowInfosReceived(in_vsyncId, in_listenerId);
  }
protected:
private:
  std::shared_ptr<IWindowInfosPublisher> _impl;
};

}  // namespace gui
}  // namespace android
}  // namespace aidl
