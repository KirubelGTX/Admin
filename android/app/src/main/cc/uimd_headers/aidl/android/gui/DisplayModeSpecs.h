/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/Arch/Android/Sdk/build-tools/36.0.0/aidl --lang=ndk -I /home/Arch/aosp-native2/libs/gui/aidl --out=/tmp/aidl-src -h /home/Arch/android-sysroot/include /home/Arch/aosp-native2/libs/gui/aidl/android/gui/DisplayModeSpecs.aidl
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <android/binder_interface_utils.h>
#include <android/binder_parcelable_utils.h>
#include <android/binder_to_string.h>
#include <aidl/android/gui/DisplayModeSpecs.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace gui {
class DisplayModeSpecs {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  class RefreshRateRanges {
  public:
    typedef std::false_type fixed_size;
    static const char* descriptor;

    class RefreshRateRange {
    public:
      typedef std::false_type fixed_size;
      static const char* descriptor;

      float min = 0.000000f;
      float max = 0.000000f;

      binder_status_t readFromParcel(const AParcel* parcel);
      binder_status_t writeToParcel(AParcel* parcel) const;

      inline bool operator==(const RefreshRateRange& _rhs) const {
        return std::tie(min, max) == std::tie(_rhs.min, _rhs.max);
      }
      inline bool operator<(const RefreshRateRange& _rhs) const {
        return std::tie(min, max) < std::tie(_rhs.min, _rhs.max);
      }
      inline bool operator!=(const RefreshRateRange& _rhs) const {
        return !(*this == _rhs);
      }
      inline bool operator>(const RefreshRateRange& _rhs) const {
        return _rhs < *this;
      }
      inline bool operator>=(const RefreshRateRange& _rhs) const {
        return !(*this < _rhs);
      }
      inline bool operator<=(const RefreshRateRange& _rhs) const {
        return !(_rhs < *this);
      }

      static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
      inline std::string toString() const {
        std::ostringstream _aidl_os;
        _aidl_os << "RefreshRateRange{";
        _aidl_os << "min: " << ::android::internal::ToString(min);
        _aidl_os << ", max: " << ::android::internal::ToString(max);
        _aidl_os << "}";
        return _aidl_os.str();
      }
    };
    ::aidl::android::gui::DisplayModeSpecs::RefreshRateRanges::RefreshRateRange physical;
    ::aidl::android::gui::DisplayModeSpecs::RefreshRateRanges::RefreshRateRange render;

    binder_status_t readFromParcel(const AParcel* parcel);
    binder_status_t writeToParcel(AParcel* parcel) const;

    inline bool operator==(const RefreshRateRanges& _rhs) const {
      return std::tie(physical, render) == std::tie(_rhs.physical, _rhs.render);
    }
    inline bool operator<(const RefreshRateRanges& _rhs) const {
      return std::tie(physical, render) < std::tie(_rhs.physical, _rhs.render);
    }
    inline bool operator!=(const RefreshRateRanges& _rhs) const {
      return !(*this == _rhs);
    }
    inline bool operator>(const RefreshRateRanges& _rhs) const {
      return _rhs < *this;
    }
    inline bool operator>=(const RefreshRateRanges& _rhs) const {
      return !(*this < _rhs);
    }
    inline bool operator<=(const RefreshRateRanges& _rhs) const {
      return !(_rhs < *this);
    }

    static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
    inline std::string toString() const {
      std::ostringstream _aidl_os;
      _aidl_os << "RefreshRateRanges{";
      _aidl_os << "physical: " << ::android::internal::ToString(physical);
      _aidl_os << ", render: " << ::android::internal::ToString(render);
      _aidl_os << "}";
      return _aidl_os.str();
    }
  };
  class IdleScreenRefreshRateConfig {
  public:
    typedef std::false_type fixed_size;
    static const char* descriptor;

    int32_t timeoutMillis = 0;

    binder_status_t readFromParcel(const AParcel* parcel);
    binder_status_t writeToParcel(AParcel* parcel) const;

    inline bool operator==(const IdleScreenRefreshRateConfig& _rhs) const {
      return std::tie(timeoutMillis) == std::tie(_rhs.timeoutMillis);
    }
    inline bool operator<(const IdleScreenRefreshRateConfig& _rhs) const {
      return std::tie(timeoutMillis) < std::tie(_rhs.timeoutMillis);
    }
    inline bool operator!=(const IdleScreenRefreshRateConfig& _rhs) const {
      return !(*this == _rhs);
    }
    inline bool operator>(const IdleScreenRefreshRateConfig& _rhs) const {
      return _rhs < *this;
    }
    inline bool operator>=(const IdleScreenRefreshRateConfig& _rhs) const {
      return !(*this < _rhs);
    }
    inline bool operator<=(const IdleScreenRefreshRateConfig& _rhs) const {
      return !(_rhs < *this);
    }

    static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
    inline std::string toString() const {
      std::ostringstream _aidl_os;
      _aidl_os << "IdleScreenRefreshRateConfig{";
      _aidl_os << "timeoutMillis: " << ::android::internal::ToString(timeoutMillis);
      _aidl_os << "}";
      return _aidl_os.str();
    }
  };
  int32_t defaultMode = 0;
  bool allowGroupSwitching = false;
  ::aidl::android::gui::DisplayModeSpecs::RefreshRateRanges primaryRanges;
  ::aidl::android::gui::DisplayModeSpecs::RefreshRateRanges appRequestRanges;
  std::optional<::aidl::android::gui::DisplayModeSpecs::IdleScreenRefreshRateConfig> idleScreenRefreshRateConfig;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const DisplayModeSpecs& _rhs) const {
    return std::tie(defaultMode, allowGroupSwitching, primaryRanges, appRequestRanges, idleScreenRefreshRateConfig) == std::tie(_rhs.defaultMode, _rhs.allowGroupSwitching, _rhs.primaryRanges, _rhs.appRequestRanges, _rhs.idleScreenRefreshRateConfig);
  }
  inline bool operator<(const DisplayModeSpecs& _rhs) const {
    return std::tie(defaultMode, allowGroupSwitching, primaryRanges, appRequestRanges, idleScreenRefreshRateConfig) < std::tie(_rhs.defaultMode, _rhs.allowGroupSwitching, _rhs.primaryRanges, _rhs.appRequestRanges, _rhs.idleScreenRefreshRateConfig);
  }
  inline bool operator!=(const DisplayModeSpecs& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const DisplayModeSpecs& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const DisplayModeSpecs& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const DisplayModeSpecs& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_LOCAL;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "DisplayModeSpecs{";
    _aidl_os << "defaultMode: " << ::android::internal::ToString(defaultMode);
    _aidl_os << ", allowGroupSwitching: " << ::android::internal::ToString(allowGroupSwitching);
    _aidl_os << ", primaryRanges: " << ::android::internal::ToString(primaryRanges);
    _aidl_os << ", appRequestRanges: " << ::android::internal::ToString(appRequestRanges);
    _aidl_os << ", idleScreenRefreshRateConfig: " << ::android::internal::ToString(idleScreenRefreshRateConfig);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace gui
}  // namespace android
}  // namespace aidl
