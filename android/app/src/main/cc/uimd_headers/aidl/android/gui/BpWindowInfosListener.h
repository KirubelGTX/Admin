/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/IWindowInfosListener.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include "aidl/android/gui/IWindowInfosListener.h"

#include <android/binder_ibinder.h>

namespace aidl {
namespace android {
namespace gui {
class BpWindowInfosListener : public ::ndk::BpCInterface<IWindowInfosListener> {
public:
  explicit BpWindowInfosListener(const ::ndk::SpAIBinder& binder);
  virtual ~BpWindowInfosListener();

  ::ndk::ScopedAStatus onWindowInfosChanged(const ::aidl::android::gui::WindowInfosUpdate& in_update) override;
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
