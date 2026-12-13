#pragma once
#include <binder/IInterface.h>
#include <binder/Parcel.h>
#include <gui/ScreenCaptureResults.h>

namespace android {
namespace gui {

class IScreenCaptureListener : public IInterface {
public:
    enum { ON_SCREEN_CAPTURE_COMPLETED = IBinder::FIRST_CALL_TRANSACTION };
    static const ::android::String16 descriptor;
    static ::android::sp<IScreenCaptureListener> asInterface(const ::android::sp<::android::IBinder>& obj);
    virtual const ::android::String16& getInterfaceDescriptor() const;
    virtual status_t onScreenCaptureCompleted(const ScreenCaptureResults& captureResults) = 0;
};

class BnScreenCaptureListener : public BnInterface<IScreenCaptureListener> {
public:
    status_t onTransact(uint32_t code, const Parcel& data, Parcel* reply, uint32_t flags = 0) override;
};

} // namespace gui
} // namespace android
