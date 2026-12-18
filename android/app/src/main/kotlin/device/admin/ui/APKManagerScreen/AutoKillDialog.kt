// AutoKillDialog.kt — dialog to set or remove an app's auto-kill timer.
// Toggle ON/OFF plus H/M/S fields with live validation.
// Saves into AutoKill.
// Used by AppActionsSheet.kt.

package device.admin.ui

import androidx.compose.foundation.layout.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import device.admin.AutoKill
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

// function:AutoKillDialog — toggle ON/OFF + H/M/S fields with live validation, saves into AutoKill. calls: AutoKill.set, AutoKill.remove, formatDuration.
@Composable
fun AutoKillDialog(
    pkg: String, name: String, currentSeconds: Int?,
    onDismiss: () -> Unit, onSnack: (String) -> Unit, onReload: () -> Unit
) {
    val scope = rememberCoroutineScope()
    var enabled by remember { mutableStateOf(currentSeconds != null) }
    var hText by remember { mutableStateOf("${currentSeconds?.div(3600) ?: 0}") }
    var mText by remember { mutableStateOf("${currentSeconds?.rem(3600)?.div(60) ?: 0}") }
    var sText by remember { mutableStateOf("${currentSeconds?.rem(60) ?: 6}") }

    val h = hText.toIntOrNull()
    val m = mText.toIntOrNull()
    val s = sText.toIntOrNull()
    val sMinRequired = (h ?: 0) == 0 && (m ?: 0) == 0
    val hValid = h != null && h <= 24
    val mValid = m != null && m <= 59
    val sValid = s != null && s <= 59 && (!sMinRequired || s >= 5)
    val canSave = !enabled || (hValid && mValid && sValid)

    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = CardBg,
        title = { Text("Auto-Kill — $name", color = Color.White) },
        text = {
            Column {
                HideBarsInDialog()
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text("Enable auto-kill", color = Color.White.copy(alpha = 0.7f))
                    Spacer(Modifier.weight(1f))
                    Switch(checked = enabled, onCheckedChange = { enabled = it },
                        colors = SwitchDefaults.colors(checkedThumbColor = CyanAccent, checkedTrackColor = CyanAccent.copy(alpha = 0.4f)))
                }
                if (enabled) {
                    Spacer(Modifier.height(8.dp))
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        listOf("H" to hText, "M" to mText, "S" to sText).forEachIndexed { i, (label, value) ->
                            val valid = listOf(hValid, mValid, sValid)[i]
                            OutlinedTextField(
                                value = value,
                                onValueChange = { v -> when(i) { 0 -> hText = v; 1 -> mText = v; 2 -> sText = v } },
                                label = { Text(label, color = if (valid) Color.Gray else RedAcc) },
                                modifier = Modifier.weight(1f),
                                colors = OutlinedTextFieldDefaults.colors(
                                    focusedBorderColor = if (valid) CyanAccent else RedAcc,
                                    unfocusedBorderColor = if (valid) Color.Gray else RedAcc,
                                    focusedTextColor = Color.White,
                                    unfocusedTextColor = Color.White
                                )
                            )
                        }
                    }
                }
            }
        },
        confirmButton = {
            TextButton(
                onClick = {
                    if (!canSave) return@TextButton
                    scope.launch(Dispatchers.IO) {
                        if (enabled) {
                            val total = ((h ?: 0) * 3600) + ((m ?: 0) * 60) + (s ?: 0)
                            AutoKill.set(pkg, total)
                            withContext(Dispatchers.Main) { onSnack("Auto-kill set: ${formatDuration(total)} for $name") }
                        } else {
                            AutoKill.remove(pkg)
                            withContext(Dispatchers.Main) { onSnack("Auto-kill removed for $name") }
                        }
                        withContext(Dispatchers.Main) { onReload() }
                    }
                    onDismiss()
                },
                enabled = canSave
            ) { Text("Save", color = if (canSave) CyanAccent else Color.Gray, fontWeight = FontWeight.Bold) }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } }
    )
}