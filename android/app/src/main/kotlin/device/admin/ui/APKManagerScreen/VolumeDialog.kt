// VolumeDialog.kt — dialog to set or remove an app's volume preset.
// Toggle ON/OFF plus a slider up to the max music volume.
// Saves into AppVolume.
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
import androidx.compose.ui.unit.sp
import device.admin.AppVolume
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

// function:VolumeDialog — toggle ON/OFF + slider, saves into AppVolume. calls: AppVolume.save.
@Composable
fun VolumeDialog(
    pkg: String, name: String, currentVolume: Int?, maxVolume: Int,
    onDismiss: () -> Unit, onSnack: (String) -> Unit, onReload: () -> Unit
) {
    val scope = rememberCoroutineScope()
    var enabled by remember { mutableStateOf(currentVolume != null) }
    var sliderVal by remember { mutableStateOf((currentVolume ?: (maxVolume / 2)).toFloat()) }

    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = CardBg,
        title = { Text("Volume — $name", color = Color.White) },
        text = {
            Column {
                HideBarsInDialog()
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text("Enable preset", color = Color.White.copy(alpha = 0.7f))
                    Spacer(Modifier.weight(1f))
                    Switch(checked = enabled, onCheckedChange = { enabled = it },
                        colors = SwitchDefaults.colors(checkedThumbColor = CyanAccent, checkedTrackColor = CyanAccent.copy(alpha = 0.4f)))
                }
                if (enabled) {
                    Spacer(Modifier.height(8.dp))
                    Text("${sliderVal.toInt()} / $maxVolume", color = Color.Gray, fontSize = 12.sp)
                    Slider(value = sliderVal, onValueChange = { sliderVal = it },
                        valueRange = 0f..maxVolume.toFloat(), steps = maxVolume - 1,
                        colors = SliderDefaults.colors(thumbColor = CyanAccent, activeTrackColor = CyanAccent))
                }
            }
        },
        confirmButton = {
            TextButton(onClick = {
                scope.launch(Dispatchers.IO) {
                    if (enabled) {
                        AppVolume.map[pkg] = sliderVal.toInt()
                        AppVolume.save()
                        withContext(Dispatchers.Main) { onSnack("Volume preset set: ${sliderVal.toInt()} for $name") }
                    } else {
                        AppVolume.map.remove(pkg)
                        AppVolume.save()
                        withContext(Dispatchers.Main) { onSnack("Volume preset removed for $name") }
                    }
                    withContext(Dispatchers.Main) { onReload() }
                }
                onDismiss()
            }) { Text("Save", color = CyanAccent, fontWeight = FontWeight.Bold) }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } }
    )
}