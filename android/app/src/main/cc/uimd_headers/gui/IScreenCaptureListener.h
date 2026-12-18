#pragma once
#include <binder/IInterface.h>
#include <binder/SafeInterface.h>
#include <gui/ScreenCaptureResults.h>

namespace android {
namespace gui {

class IScreenCaptureListener : public IInterface {
public:
    static const ::android::String16 descriptor;
    static ::android::sp<IScreenCaptureListener> asInterface(const ::android::sp<::android::IBinder>& obj);
    virtual const ::android::String16& getInterfaceDescriptor() const;
    virtual status_t onScreenCaptureComplete(const ScreenCaptureResults& captureResults) = 0;
};

class BnScreenCaptureListener : public SafeBnInterface<IScreenCaptureListener> {
public:
    BnScreenCaptureListener()
          : SafeBnInterface<IScreenCaptureListener>("android.gui.IScreenCaptureListener") {}
};

} // namespace gui
} // namespace android
