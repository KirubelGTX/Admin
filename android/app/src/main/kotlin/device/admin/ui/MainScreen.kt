// MainScreen.kt — root Compose entry point. manages verify/dashboard state.
// Shows VerifyScreen first, then DashboardScreen after unlock.
// Called by MainActivity. All sub-screens live in ui/ folder.
package device.admin.ui

import androidx.compose.runtime.*

// function:MainScreen — root composable, holds screen state (verify/dashboard). calls: VerifyScreen, DashboardScreen.
@Composable
fun MainScreen() {
    var screen by remember { mutableStateOf("verify") }
    var masterPassword by remember { mutableStateOf("") }

    when (screen) {
        "verify" -> VerifyScreen(
            onUnlock = { password ->
                masterPassword = password
                screen = "dashboard"
            }
        )
        "dashboard" -> DashboardScreen(masterPassword = masterPassword)
    }
}