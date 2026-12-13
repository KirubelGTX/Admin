#pragma once
#include <cstdint>
namespace android::gui {
enum class TrustedOverlay : int32_t { UNSET = 0, DISABLED = 1, ENABLED = 2 };
}
namespace aidl::android::gui { using ::android::gui::TrustedOverlay; }
