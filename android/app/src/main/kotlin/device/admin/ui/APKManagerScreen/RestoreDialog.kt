// RestoreDialog.kt — dialog for "Restore data": spinner while running, live daemon output.
// Starts Restore.run once when shown, Close unlocks when the job ends.
// Used by AppActionsSheet.kt.

package device.admin.ui

import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import device.admin.Restore

// function:RestoreDialog — spinner + live restore output, runs the restore once on show. calls: Restore.run, HideBarsInDialog.
@Composable
fun RestoreDialog(pkg: String, name: String, apkPath: String, uid: Int, zipPath: String, onDismiss: () -> Unit) {
    val lines = remember { mutableStateListOf<String>() }
    var running by remember { mutableStateOf(true) }
    val scroll = rememberScrollState()

    LaunchedEffect(pkg) {
        Restore.run(pkg, apkPath, uid, zipPath, onLine = { lines.add(it) }, onDone = { running = false })
    }
    LaunchedEffect(lines.size) { scroll.animateScrollTo(scroll.maxValue) }

    AlertDialog(
        onDismissRequest = { if (!running) onDismiss() },
        containerColor = CardBg,
        title = { Text("Restore — $name", color = Color.White) },
        text = {
            Column {
                HideBarsInDialog()
                if (running) CircularProgressIndicator(color = CyanAccent)
                Spacer(Modifier.height(8.dp))
                Column(modifier = Modifier.heightIn(max = 300.dp).verticalScroll(scroll)) {
                    lines.forEach { Text(it, color = Color.Gray, fontSize = 11.sp) }
                }
            }
        },
        confirmButton = {
            TextButton(onClick = onDismiss, enabled = !running) {
                Text("Close", color = if (running) Color.Gray else CyanAccent)
            }
        }
    )
}