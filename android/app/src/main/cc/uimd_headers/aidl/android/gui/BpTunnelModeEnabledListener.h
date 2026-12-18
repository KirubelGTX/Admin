/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/ITunnelModeEnabledListener.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include "aidl/android/gui/ITunnelModeEnabledListener.h"

#include <android/binder_ibinder.h>

namespace aidl {
namespace android {
namespace gui {
class BpTunnelModeEnabledListener : public ::ndk::BpCInterface<ITunnelModeEnabledListener> {
public:
  explicit BpTunnelModeEnabledListener(const ::ndk::SpAIBinder& binder);
  virtual ~BpTunnelModeEnabledListener();

  ::ndk::ScopedAStatus onTunnelModeEnabledChanged(bool in_enabled) override;
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
