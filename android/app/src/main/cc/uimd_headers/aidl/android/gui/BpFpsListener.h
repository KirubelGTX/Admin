/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/IFpsListener.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include "aidl/android/gui/IFpsListener.h"

#include <android/binder_ibinder.h>

namespace aidl {
namespace android {
namespace gui {
class BpFpsListener : public ::ndk::BpCInterface<IFpsListener> {
public:
  explicit BpFpsListener(const ::ndk::SpAIBinder& binder);
  virtual ~BpFpsListener();

  ::ndk::ScopedAStatus onFpsReported(float in_fps) override;
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
