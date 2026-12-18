#pragma once
#include <cstdint>
namespace aidl::android::hardware::graphics::common {
enum class DisplayHotplugEvent : int32_t { DISCONNECT = 0, CONNECT = 1 };
}
