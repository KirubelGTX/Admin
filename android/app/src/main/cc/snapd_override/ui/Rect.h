#pragma once
#include <log/log.h>
#include <utils/Log.h>
#include <utils/TypeHelpers.h>
#include <math/HashCombine.h>
#include <binder/Parcel.h>
#include <binder/Parcelable.h>
#include <ui/FloatRect.h>
#include <ui/Point.h>
#include <ui/Size.h>
#include <android/rect.h>
#include <ostream>
#include <sstream>

namespace android {

class Rect : public ARect, public Parcelable {
public:
    typedef ARect::value_type value_type;

    static const Rect INVALID_RECT;
    static const Rect EMPTY_RECT;

    inline Rect() : Rect(INVALID_RECT) {}

    template <typename T>
    inline Rect(T w, T h) {
        if (w > INT32_MAX) w = INT32_MAX;
        if (h > INT32_MAX) h = INT32_MAX;
        left = top = 0;
        right = static_cast<int32_t>(w);
        bottom = static_cast<int32_t>(h);
    }

    inline Rect(int32_t l, int32_t t, int32_t r, int32_t b) {
        left = l; top = t; right = r; bottom = b;
    }

    inline Rect(const Point& lt, const Point& rb) {
        left = lt.x; top = lt.y; right = rb.x; bottom = rb.y;
    }

    void makeInvalid();

    inline void clear() { left = top = right = bottom = 0; }
    inline bool isValid() const { return (getWidth() >= 0) && (getHeight() >= 0); }
    inline bool isEmpty() const { return (getWidth() <= 0) || (getHeight() <= 0); }
    inline int32_t getWidth() const { return right - left; }
    inline int32_t getHeight() const { return bottom - top; }
    ui::Size getSize() const { return ui::Size(getWidth(), getHeight()); }
    inline Rect getBounds() const { return Rect(right - left, bottom - top); }

    inline bool operator == (const Rect& rhs) const {
        return (left == rhs.left) && (top == rhs.top) &&
               (right == rhs.right) && (bottom == rhs.bottom);
    }
    inline bool operator != (const Rect& rhs) const { return !operator == (rhs); }
    bool operator < (const Rect& rhs) const;

    const Rect operator + (const Point& rhs) const;
    const Rect operator - (const Point& rhs) const;
    Rect& operator += (const Point& rhs) { return offsetBy(rhs.x, rhs.y); }
    Rect& operator -= (const Point& rhs) { return offsetBy(-rhs.x, -rhs.y); }

    Rect& offsetToOrigin() { right -= left; bottom -= top; left = top = 0; return *this; }
    Rect& offsetTo(const Point& p) { return offsetTo(p.x, p.y); }
    Rect& offsetBy(const Point& dp) { return offsetBy(dp.x, dp.y); }
    Rect& offsetTo(int32_t x, int32_t y);
    Rect& offsetBy(int32_t x, int32_t y);
    Rect& inset(int32_t _left, int32_t _top, int32_t _right, int32_t _bottom);
    bool intersect(const Rect& with, Rect* result) const;
    Rect transform(uint32_t xform, int32_t width, int32_t height) const;
    Rect reduce(const Rect& exclude) const;

    inline int32_t width() const { return getWidth(); }
    inline int32_t height() const { return getHeight(); }
    inline void set(const Rect& rhs) { operator = (rhs); }

    virtual status_t writeToParcel(Parcel* parcel) const override {
        return parcel->write(this, sizeof(ARect));
    }
    virtual status_t readFromParcel(const Parcel* parcel) override {
        return parcel->read(this, sizeof(ARect));
    }
};

std::string to_string(const android::Rect& rect);
void PrintTo(const Rect& rect, ::std::ostream* os);
ANDROID_BASIC_TYPES_TRAITS(Rect)

} // namespace android

namespace std {
template <>
struct hash<android::Rect> {
    size_t operator()(const android::Rect& rect) const {
        return android::hashCombine(rect.left, rect.top, rect.right, rect.bottom);
    }
};
} // namespace std
