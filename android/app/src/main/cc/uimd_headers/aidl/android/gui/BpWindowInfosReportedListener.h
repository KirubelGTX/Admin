/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk --structured -I/home/Arch/aosp-native2/libs/gui -I/home/Arch/aosp-native2/libs/gui/aidl -I/home/Arch/aosp-native2/libs/input -I/home/Arch/hardware-interfaces/graphics/common/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/android/gui/IWindowInfosReportedListener.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include "aidl/android/gui/IWindowInfosReportedListener.h"

#include <android/binder_ibinder.h>

namespace aidl {
namespace android {
namespace gui {
class BpWindowInfosReportedListener : public ::ndk::BpCInterface<IWindowInfosReportedListener> {
public:
  explicit BpWindowInfosReportedListener(const ::ndk::SpAIBinder& binder);
  virtual ~BpWindowInfosReportedListener();

  ::ndk::ScopedAStatus onWindowInfosReported() override;
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
