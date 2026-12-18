/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/IHdrLayerInfoListener.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include "aidl/android/gui/IHdrLayerInfoListener.h"

#include <android/binder_ibinder.h>

namespace aidl {
namespace android {
namespace gui {
class BpHdrLayerInfoListener : public ::ndk::BpCInterface<IHdrLayerInfoListener> {
public:
  explicit BpHdrLayerInfoListener(const ::ndk::SpAIBinder& binder);
  virtual ~BpHdrLayerInfoListener();

  ::ndk::ScopedAStatus onHdrLayerInfoChanged(int32_t in_numberOfHdrLayers, int32_t in_maxW, int32_t in_maxH, int32_t in_flags, float in_maxDesiredHdrSdrRatio) override;
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
