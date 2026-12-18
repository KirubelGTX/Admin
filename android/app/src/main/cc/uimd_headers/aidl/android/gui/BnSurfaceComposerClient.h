/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/ISurfaceComposerClient.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include "aidl/android/gui/ISurfaceComposerClient.h"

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
class BnSurfaceComposerClient : public ::ndk::BnCInterface<ISurfaceComposerClient> {
public:
  BnSurfaceComposerClient();
  virtual ~BnSurfaceComposerClient();
protected:
  ::ndk::SpAIBinder createBinder() override;
private:
};
class ISurfaceComposerClientDelegator : public BnSurfaceComposerClient {
public:
  explicit ISurfaceComposerClientDelegator(const std::shared_ptr<ISurfaceComposerClient> &impl) : _impl(impl) {
  }

  ::ndk::ScopedAStatus createSurface(const std::string& in_name, int32_t in_flags, const ::ndk::SpAIBinder& in_parent, const ::aidl::android::gui::LayerMetadata& in_metadata, ::aidl::android::gui::CreateSurfaceResult* _aidl_return) override {
    return _impl->createSurface(in_name, in_flags, in_parent, in_metadata, _aidl_return);
  }
  ::ndk::ScopedAStatus clearLayerFrameStats(const ::ndk::SpAIBinder& in_handle) override {
    return _impl->clearLayerFrameStats(in_handle);
  }
  ::ndk::ScopedAStatus getLayerFrameStats(const ::ndk::SpAIBinder& in_handle, ::aidl::android::gui::FrameStats* _aidl_return) override {
    return _impl->getLayerFrameStats(in_handle, _aidl_return);
  }
  ::ndk::ScopedAStatus mirrorSurface(const ::ndk::SpAIBinder& in_mirrorFromHandle, ::aidl::android::gui::CreateSurfaceResult* _aidl_return) override {
    return _impl->mirrorSurface(in_mirrorFromHandle, _aidl_return);
  }
  ::ndk::ScopedAStatus mirrorDisplay(int64_t in_displayId, ::aidl::android::gui::CreateSurfaceResult* _aidl_return) override {
    return _impl->mirrorDisplay(in_displayId, _aidl_return);
  }
  ::ndk::ScopedAStatus getSchedulingPolicy(::aidl::android::gui::SchedulingPolicy* _aidl_return) override {
    return _impl->getSchedulingPolicy(_aidl_return);
  }
protected:
private:
  std::shared_ptr<ISurfaceComposerClient> _impl;
};

}  // namespace gui
}  // namespace android
}  // namespace aidl
