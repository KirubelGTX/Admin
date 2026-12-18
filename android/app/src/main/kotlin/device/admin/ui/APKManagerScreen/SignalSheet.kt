// SignalSheet.kt — nested sheet that sends a signal to one process.
// Lists SIGINT, SIGKILL, SIGCONT, SIGTERM, SIGSTOP.
// Used by AppActionsSheet.kt.

package device.admin.ui

import android.content.Context
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import device.admin.Scanner
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

// function:SignalSheet — nested sheet listing SIGINT/SIGKILL/SIGCONT/SIGTERM/SIGSTOP. calls: Scanner.sendSignal.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun SignalSheet(
    pid: Int, name: String, ctx: Context,
    onDismiss: () -> Unit, onSnack: (String) -> Unit, onReload: () -> Unit
) {
    val scope = rememberCoroutineScope()
    val signals = listOf("SIGINT", "SIGKILL", "SIGCONT", "SIGTERM", "SIGSTOP")
    ModalBottomSheet(onDismissRequest = onDismiss, containerColor = CardBg) {
        Column(modifier = Modifier.padding(bottom = 24.dp)) {
            HideBarsInDialog()
            Text("Signal → $name (pid $pid)", color = Color.White, fontWeight = FontWeight.Bold,
                modifier = Modifier.padding(horizontal = 16.dp, vertical = 8.dp))
            signals.forEach { sig ->
                SheetItem(sig) {
                    scope.launch(Dispatchers.IO) {
                        val ok = Scanner.sendSignal(pid, sig)
                        withContext(Dispatchers.Main) {
                            onSnack(if (ok) "Sent $sig to $name" else "Failed to send $sig")
                            onReload()
                        }
                    }
                    onDismiss()
                }
            }
        }
    }
}