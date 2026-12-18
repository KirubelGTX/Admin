// ZipPickerDialog.kt — small folder browser to pick a backup .zip.
// Starts at /data/admin/backup, folders open on tap, only .zip files show.
// Taps wait while a folder is loading. Used by AppActionsSheet.kt.

package device.admin.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import device.admin.ZipList

// function:ZipPickerDialog — folder browser dialog, gives back the full path of the tapped zip. calls: ZipList.load, HideBarsInDialog.
@Composable
fun ZipPickerDialog(onPick: (String) -> Unit, onDismiss: () -> Unit) {
    var path by remember { mutableStateOf("/data/admin/backup") }
    var entries by remember { mutableStateOf<List<Pair<String, Boolean>>>(emptyList()) }
    var loading by remember { mutableStateOf(true) }

    LaunchedEffect(path) {
        loading = true
        ZipList.load(path) { entries = it; loading = false }
    }

    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = CardBg,
        title = { Text("Pick backup zip", color = Color.White) },
        text = {
            Column {
                HideBarsInDialog()
                Text(path, color = Color.Gray, fontSize = 11.sp)
                Spacer(Modifier.height(8.dp))
                if (loading) CircularProgressIndicator(color = CyanAccent)
                else if (entries.isEmpty()) Text("No zip files here", color = Color.Gray)
                LazyColumn(modifier = Modifier.heightIn(max = 300.dp)) {
                    if (path != "/") {
                        item {
                            Text("⬆️ ..", color = CyanAccent, fontSize = 14.sp,
                                modifier = Modifier.fillMaxWidth()
                                    .clickable(enabled = !loading) { path = path.substringBeforeLast('/').ifEmpty { "/" } }
                                    .padding(vertical = 10.dp))
                        }
                    }
                    items(entries, key = { it.first }) { e ->
                        Text(if (e.second) "📁 ${e.first}" else "📦 ${e.first}", color = Color.White, fontSize = 14.sp,
                            modifier = Modifier.fillMaxWidth()
                                .clickable(enabled = !loading) {
                                    val full = if (path == "/") "/${e.first}" else "$path/${e.first}"
                                    if (e.second) path = full else onPick(full)
                                }
                                .padding(vertical = 10.dp))
                    }
                }
            }
        },
        confirmButton = { TextButton(onClick = onDismiss) { Text("Cancel", color = CyanAccent) } }
    )
}