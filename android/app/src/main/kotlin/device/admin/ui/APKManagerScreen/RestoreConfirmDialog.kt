// RestoreConfirmDialog.kt — "are you sure" step before a restore.
// Warns that current app data gets overwritten and shows the picked zip.
// Used by AppActionsSheet.kt.

package device.admin.ui

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.height
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

// function:RestoreConfirmDialog — asks to confirm restoring the picked zip over the app's data. calls: HideBarsInDialog.
@Composable
fun RestoreConfirmDialog(name: String, zipPath: String, onConfirm: () -> Unit, onDismiss: () -> Unit) {
    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = CardBg,
        title = { Text("Restore — $name", color = Color.White) },
        text = {
            Column {
                HideBarsInDialog()
                Text("This stops the app and overwrites its current data.", color = Color.White.copy(alpha = 0.7f))
                Spacer(Modifier.height(8.dp))
                Text(zipPath, color = Color.Gray, fontSize = 11.sp)
            }
        },
        confirmButton = { TextButton(onClick = onConfirm) { Text("Restore", color = RedAcc, fontWeight = FontWeight.Bold) } },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } }
    )
}