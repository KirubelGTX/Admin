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

namespace aidl {
namespace android {
namespace gui {
class BpDisplayEventConnection : public ::ndk::BpCInterface<IDisplayEventConnection> {
public:
  explicit BpDisplayEventConnection(const ::ndk::SpAIBinder& binder);
  virtual ~BpDisplayEventConnection();

  ::ndk::ScopedAStatus stealReceiveChannel(::aidl::android::gui::BitTube* out_outChannel) override;
  ::ndk::ScopedAStatus setVsyncRate(int32_t in_count) override;
  ::ndk::ScopedAStatus requestNextVsync() override;
  ::ndk::ScopedAStatus getLatestVsyncEventData(::aidl::android::gui::ParcelableVsyncEventData* _aidl_return) override;
  ::ndk::ScopedAStatus getSchedulingPolicy(::aidl::android::gui::SchedulingPolicy* _aidl_return) override;
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
