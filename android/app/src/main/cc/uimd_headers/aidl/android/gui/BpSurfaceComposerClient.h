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

namespace aidl {
namespace android {
namespace gui {
class BpSurfaceComposerClient : public ::ndk::BpCInterface<ISurfaceComposerClient> {
public:
  explicit BpSurfaceComposerClient(const ::ndk::SpAIBinder& binder);
  virtual ~BpSurfaceComposerClient();

  ::ndk::ScopedAStatus createSurface(const std::string& in_name, int32_t in_flags, const ::ndk::SpAIBinder& in_parent, const ::aidl::android::gui::LayerMetadata& in_metadata, ::aidl::android::gui::CreateSurfaceResult* _aidl_return) override;
  ::ndk::ScopedAStatus clearLayerFrameStats(const ::ndk::SpAIBinder& in_handle) override;
  ::ndk::ScopedAStatus getLayerFrameStats(const ::ndk::SpAIBinder& in_handle, ::aidl::android::gui::FrameStats* _aidl_return) override;
  ::ndk::ScopedAStatus mirrorSurface(const ::ndk::SpAIBinder& in_mirrorFromHandle, ::aidl::android::gui::CreateSurfaceResult* _aidl_return) override;
  ::ndk::ScopedAStatus mirrorDisplay(int64_t in_displayId, ::aidl::android::gui::CreateSurfaceResult* _aidl_return) override;
  ::ndk::ScopedAStatus getSchedulingPolicy(::aidl::android::gui::SchedulingPolicy* _aidl_return) override;
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
