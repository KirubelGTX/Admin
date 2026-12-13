/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/DeviceProductInfo.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include <array>
#include <cassert>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>
#include <android/binder_enums.h>
#include <android/binder_interface_utils.h>
#include <android/binder_parcelable_utils.h>
#include <android/binder_to_string.h>
#include <aidl/android/gui/DeviceProductInfo.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

#ifndef __BIONIC__
#define __assert2(a,b,c,d) ((void)0)
#endif

namespace aidl {
namespace android {
namespace gui {
class DeviceProductInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  class ModelYear {
  public:
    typedef std::false_type fixed_size;
    static const char* descriptor;

    int32_t year = 0;

    binder_status_t readFromParcel(const AParcel* parcel);
    binder_status_t writeToParcel(AParcel* parcel) const;

    inline bool operator==(const ModelYear& _rhs) const {
      return std::tie(year) == std::tie(_rhs.year);
    }
    inline bool operator<(const ModelYear& _rhs) const {
      return std::tie(year) < std::tie(_rhs.year);
    }
    inline bool operator!=(const ModelYear& _rhs) const {
      return !(*this == _rhs);
    }
    inline bool operator>(const ModelYear& _rhs) const {
      return _rhs < *this;
    }
    inline bool operator>=(const ModelYear& _rhs) const {
      return !(*this < _rhs);
    }
    inline bool operator<=(const ModelYear& _rhs) const {
      return !(_rhs < *this);
    }

    static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
    inline std::string toString() const {
      std::ostringstream _aidl_os;
      _aidl_os << "ModelYear{";
      _aidl_os << "year: " << ::android::internal::ToString(year);
      _aidl_os << "}";
      return _aidl_os.str();
    }
  };
  class ManufactureYear {
  public:
    typedef std::false_type fixed_size;
    static const char* descriptor;

    ::aidl::android::gui::DeviceProductInfo::ModelYear modelYear;

    binder_status_t readFromParcel(const AParcel* parcel);
    binder_status_t writeToParcel(AParcel* parcel) const;

    inline bool operator==(const ManufactureYear& _rhs) const {
      return std::tie(modelYear) == std::tie(_rhs.modelYear);
    }
    inline bool operator<(const ManufactureYear& _rhs) const {
      return std::tie(modelYear) < std::tie(_rhs.modelYear);
    }
    inline bool operator!=(const ManufactureYear& _rhs) const {
      return !(*this == _rhs);
    }
    inline bool operator>(const ManufactureYear& _rhs) const {
      return _rhs < *this;
    }
    inline bool operator>=(const ManufactureYear& _rhs) const {
      return !(*this < _rhs);
    }
    inline bool operator<=(const ManufactureYear& _rhs) const {
      return !(_rhs < *this);
    }

    static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
    inline std::string toString() const {
      std::ostringstream _aidl_os;
      _aidl_os << "ManufactureYear{";
      _aidl_os << "modelYear: " << ::android::internal::ToString(modelYear);
      _aidl_os << "}";
      return _aidl_os.str();
    }
  };
  class ManufactureWeekAndYear {
  public:
    typedef std::false_type fixed_size;
    static const char* descriptor;

    ::aidl::android::gui::DeviceProductInfo::ManufactureYear manufactureYear;
    int32_t week = 0;

    binder_status_t readFromParcel(const AParcel* parcel);
    binder_status_t writeToParcel(AParcel* parcel) const;

    inline bool operator==(const ManufactureWeekAndYear& _rhs) const {
      return std::tie(manufactureYear, week) == std::tie(_rhs.manufactureYear, _rhs.week);
    }
    inline bool operator<(const ManufactureWeekAndYear& _rhs) const {
      return std::tie(manufactureYear, week) < std::tie(_rhs.manufactureYear, _rhs.week);
    }
    inline bool operator!=(const ManufactureWeekAndYear& _rhs) const {
      return !(*this == _rhs);
    }
    inline bool operator>(const ManufactureWeekAndYear& _rhs) const {
      return _rhs < *this;
    }
    inline bool operator>=(const ManufactureWeekAndYear& _rhs) const {
      return !(*this < _rhs);
    }
    inline bool operator<=(const ManufactureWeekAndYear& _rhs) const {
      return !(_rhs < *this);
    }

    static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
    inline std::string toString() const {
      std::ostringstream _aidl_os;
      _aidl_os << "ManufactureWeekAndYear{";
      _aidl_os << "manufactureYear: " << ::android::internal::ToString(manufactureYear);
      _aidl_os << ", week: " << ::android::internal::ToString(week);
      _aidl_os << "}";
      return _aidl_os.str();
    }
  };
  class ManufactureOrModelDate {
  public:
    typedef std::false_type fixed_size;
    static const char* descriptor;

    enum class Tag : int32_t {
      modelYear = 0,
      manufactureYear = 1,
      manufactureWeekAndYear = 2,
    };

    // Expose tag symbols for legacy code
    static const inline Tag modelYear = Tag::modelYear;
    static const inline Tag manufactureYear = Tag::manufactureYear;
    static const inline Tag manufactureWeekAndYear = Tag::manufactureWeekAndYear;

    template<typename _Tp>
    static constexpr bool _not_self = !std::is_same_v<std::remove_cv_t<std::remove_reference_t<_Tp>>, ManufactureOrModelDate>;

    ManufactureOrModelDate() : _value(std::in_place_index<static_cast<size_t>(modelYear)>, ::aidl::android::gui::DeviceProductInfo::ModelYear()) { }

    template <typename _Tp, typename = std::enable_if_t<
        _not_self<_Tp> &&
        std::is_constructible_v<std::variant<::aidl::android::gui::DeviceProductInfo::ModelYear, ::aidl::android::gui::DeviceProductInfo::ManufactureYear, ::aidl::android::gui::DeviceProductInfo::ManufactureWeekAndYear>, _Tp>
      >>
    // NOLINTNEXTLINE(google-explicit-constructor)
    constexpr ManufactureOrModelDate(_Tp&& _arg)
        : _value(std::forward<_Tp>(_arg)) {}

    template <size_t _Np, typename... _Tp>
    constexpr explicit ManufactureOrModelDate(std::in_place_index_t<_Np>, _Tp&&... _args)
        : _value(std::in_place_index<_Np>, std::forward<_Tp>(_args)...) {}

    template <Tag _tag, typename... _Tp>
    static ManufactureOrModelDate make(_Tp&&... _args) {
      return ManufactureOrModelDate(std::in_place_index<static_cast<size_t>(_tag)>, std::forward<_Tp>(_args)...);
    }

    template <Tag _tag, typename _Tp, typename... _Up>
    static ManufactureOrModelDate make(std::initializer_list<_Tp> _il, _Up&&... _args) {
      return ManufactureOrModelDate(std::in_place_index<static_cast<size_t>(_tag)>, std::move(_il), std::forward<_Up>(_args)...);
    }

    Tag getTag() const {
      return static_cast<Tag>(_value.index());
    }

    template <Tag _tag>
    const auto& get() const {
      if (getTag() != _tag) { __assert2(__FILE__, __LINE__, __PRETTY_FUNCTION__, "bad access: a wrong tag"); }
      return std::get<static_cast<size_t>(_tag)>(_value);
    }

    template <Tag _tag>
    auto& get() {
      if (getTag() != _tag) { __assert2(__FILE__, __LINE__, __PRETTY_FUNCTION__, "bad access: a wrong tag"); }
      return std::get<static_cast<size_t>(_tag)>(_value);
    }

    template <Tag _tag, typename... _Tp>
    void set(_Tp&&... _args) {
      _value.emplace<static_cast<size_t>(_tag)>(std::forward<_Tp>(_args)...);
    }

    binder_status_t readFromParcel(const AParcel* _parcel);
    binder_status_t writeToParcel(AParcel* _parcel) const;

    inline bool operator==(const ManufactureOrModelDate& _rhs) const {
      return _value == _rhs._value;
    }
    inline bool operator<(const ManufactureOrModelDate& _rhs) const {
      return _value < _rhs._value;
    }
    inline bool operator!=(const ManufactureOrModelDate& _rhs) const {
      return !(*this == _rhs);
    }
    inline bool operator>(const ManufactureOrModelDate& _rhs) const {
      return _rhs < *this;
    }
    inline bool operator>=(const ManufactureOrModelDate& _rhs) const {
      return !(*this < _rhs);
    }
    inline bool operator<=(const ManufactureOrModelDate& _rhs) const {
      return !(_rhs < *this);
    }

    static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
    inline std::string toString() const {
      std::ostringstream os;
      os << "ManufactureOrModelDate{";
      switch (getTag()) {
      case modelYear: os << "modelYear: " << ::android::internal::ToString(get<modelYear>()); break;
      case manufactureYear: os << "manufactureYear: " << ::android::internal::ToString(get<manufactureYear>()); break;
      case manufactureWeekAndYear: os << "manufactureWeekAndYear: " << ::android::internal::ToString(get<manufactureWeekAndYear>()); break;
      }
      os << "}";
      return os.str();
    }
  private:
    std::variant<::aidl::android::gui::DeviceProductInfo::ModelYear, ::aidl::android::gui::DeviceProductInfo::ManufactureYear, ::aidl::android::gui::DeviceProductInfo::ManufactureWeekAndYear> _value;
  };
  std::string name;
  std::vector<uint8_t> manufacturerPnpId;
  std::string productId;
  ::aidl::android::gui::DeviceProductInfo::ManufactureOrModelDate manufactureOrModelDate;
  std::vector<uint8_t> relativeAddress;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const DeviceProductInfo& _rhs) const {
    return std::tie(name, manufacturerPnpId, productId, manufactureOrModelDate, relativeAddress) == std::tie(_rhs.name, _rhs.manufacturerPnpId, _rhs.productId, _rhs.manufactureOrModelDate, _rhs.relativeAddress);
  }
  inline bool operator<(const DeviceProductInfo& _rhs) const {
    return std::tie(name, manufacturerPnpId, productId, manufactureOrModelDate, relativeAddress) < std::tie(_rhs.name, _rhs.manufacturerPnpId, _rhs.productId, _rhs.manufactureOrModelDate, _rhs.relativeAddress);
  }
  inline bool operator!=(const DeviceProductInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const DeviceProductInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const DeviceProductInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const DeviceProductInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "DeviceProductInfo{";
    _aidl_os << "name: " << ::android::internal::ToString(name);
    _aidl_os << ", manufacturerPnpId: " << ::android::internal::ToString(manufacturerPnpId);
    _aidl_os << ", productId: " << ::android::internal::ToString(productId);
    _aidl_os << ", manufactureOrModelDate: " << ::android::internal::ToString(manufactureOrModelDate);
    _aidl_os << ", relativeAddress: " << ::android::internal::ToString(relativeAddress);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
namespace aidl {
namespace android {
namespace gui {
[[nodiscard]] static inline std::string toString(DeviceProductInfo::ManufactureOrModelDate::Tag val) {
  switch(val) {
  case DeviceProductInfo::ManufactureOrModelDate::Tag::modelYear:
    return "modelYear";
  case DeviceProductInfo::ManufactureOrModelDate::Tag::manufactureYear:
    return "manufactureYear";
  case DeviceProductInfo::ManufactureOrModelDate::Tag::manufactureWeekAndYear:
    return "manufactureWeekAndYear";
  default:
    return std::to_string(static_cast<int32_t>(val));
  }
}
}  // namespace gui
}  // namespace android
}  // namespace aidl
namespace ndk {
namespace internal {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc++17-extensions"
template <>
constexpr inline std::array<aidl::android::gui::DeviceProductInfo::ManufactureOrModelDate::Tag, 3> enum_values<aidl::android::gui::DeviceProductInfo::ManufactureOrModelDate::Tag> = {
  aidl::android::gui::DeviceProductInfo::ManufactureOrModelDate::Tag::modelYear,
  aidl::android::gui::DeviceProductInfo::ManufactureOrModelDate::Tag::manufactureYear,
  aidl::android::gui::DeviceProductInfo::ManufactureOrModelDate::Tag::manufactureWeekAndYear,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
