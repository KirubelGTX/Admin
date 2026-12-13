/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/ISurfaceComposerClient.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include <cstdint>
#include <gui/LayerMetadata.h>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <android/binder_interface_utils.h>
#include <aidl/android/gui/CreateSurfaceResult.h>
#include <aidl/android/gui/FrameStats.h>
#include <aidl/android/gui/SchedulingPolicy.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::gui {
class CreateSurfaceResult;
class FrameStats;
class SchedulingPolicy;
}  // namespace aidl::android::gui
namespace aidl {
namespace android {
namespace gui {
class ISurfaceComposerClientDelegator;

class ISurfaceComposerClient : public ::ndk::ICInterface {
public:
  typedef ISurfaceComposerClientDelegator DefaultDelegator;
  static const char* descriptor;
  ISurfaceComposerClient();
  virtual ~ISurfaceComposerClient();

  enum : int32_t { eHidden = 4 };
  enum : int32_t { eDestroyBackbuffer = 32 };
  enum : int32_t { eSkipScreenshot = 64 };
  enum : int32_t { eSecure = 128 };
  enum : int32_t { eNonPremultiplied = 256 };
  enum : int32_t { eOpaque = 1024 };
  enum : int32_t { eProtectedByApp = 2048 };
  enum : int32_t { eProtectedByDRM = 4096 };
  enum : int32_t { eCursorWindow = 8192 };
  enum : int32_t { eNoColorFill = 16384 };
  enum : int32_t { eFXSurfaceBufferQueue = 0 };
  enum : int32_t { eFXSurfaceEffect = 131072 };
  enum : int32_t { eFXSurfaceBufferState = 262144 };
  enum : int32_t { eFXSurfaceContainer = 524288 };
  enum : int32_t { eFXSurfaceMask = 983040 };
  static constexpr uint32_t TRANSACTION_createSurface = FIRST_CALL_TRANSACTION + 0;
  static constexpr uint32_t TRANSACTION_clearLayerFrameStats = FIRST_CALL_TRANSACTION + 1;
  static constexpr uint32_t TRANSACTION_getLayerFrameStats = FIRST_CALL_TRANSACTION + 2;
  static constexpr uint32_t TRANSACTION_mirrorSurface = FIRST_CALL_TRANSACTION + 3;
  static constexpr uint32_t TRANSACTION_mirrorDisplay = FIRST_CALL_TRANSACTION + 4;
  static constexpr uint32_t TRANSACTION_getSchedulingPolicy = FIRST_CALL_TRANSACTION + 5;

  static std::shared_ptr<ISurfaceComposerClient> fromBinder(const ::ndk::SpAIBinder& binder);
  static binder_status_t writeToParcel(AParcel* parcel, const std::shared_ptr<ISurfaceComposerClient>& instance);
  static binder_status_t readFromParcel(const AParcel* parcel, std::shared_ptr<ISurfaceComposerClient>* instance);
  static bool setDefaultImpl(const std::shared_ptr<ISurfaceComposerClient>& impl);
  static const std::shared_ptr<ISurfaceComposerClient>& getDefaultImpl();
  virtual ::ndk::ScopedAStatus createSurface(const std::string& in_name, int32_t in_flags, const ::ndk::SpAIBinder& in_parent, const ::aidl::android::gui::LayerMetadata& in_metadata, ::aidl::android::gui::CreateSurfaceResult* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus clearLayerFrameStats(const ::ndk::SpAIBinder& in_handle) = 0;
  virtual ::ndk::ScopedAStatus getLayerFrameStats(const ::ndk::SpAIBinder& in_handle, ::aidl::android::gui::FrameStats* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus mirrorSurface(const ::ndk::SpAIBinder& in_mirrorFromHandle, ::aidl::android::gui::CreateSurfaceResult* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus mirrorDisplay(int64_t in_displayId, ::aidl::android::gui::CreateSurfaceResult* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus getSchedulingPolicy(::aidl::android::gui::SchedulingPolicy* _aidl_return) = 0;
private:
  static std::shared_ptr<ISurfaceComposerClient> default_impl;
};
class ISurfaceComposerClientDefault : public ISurfaceComposerClient {
public:
  ::ndk::ScopedAStatus createSurface(const std::string& in_name, int32_t in_flags, const ::ndk::SpAIBinder& in_parent, const ::aidl::android::gui::LayerMetadata& in_metadata, ::aidl::android::gui::CreateSurfaceResult* _aidl_return) override;
  ::ndk::ScopedAStatus clearLayerFrameStats(const ::ndk::SpAIBinder& in_handle) override;
  ::ndk::ScopedAStatus getLayerFrameStats(const ::ndk::SpAIBinder& in_handle, ::aidl::android::gui::FrameStats* _aidl_return) override;
  ::ndk::ScopedAStatus mirrorSurface(const ::ndk::SpAIBinder& in_mirrorFromHandle, ::aidl::android::gui::CreateSurfaceResult* _aidl_return) override;
  ::ndk::ScopedAStatus mirrorDisplay(int64_t in_displayId, ::aidl::android::gui::CreateSurfaceResult* _aidl_return) override;
  ::ndk::ScopedAStatus getSchedulingPolicy(::aidl::android::gui::SchedulingPolicy* _aidl_return) override;
  ::ndk::SpAIBinder asBinder() override;
  bool isRemote() override;
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
