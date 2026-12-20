// LocationNameDialog.kt — dialog shown when a location reminder is saved: name box + optional description box.
// Name can't be empty or already used. Description may stay empty.
// Calls HideBarsInDialog. Called by TopicsScreen.
package device.admin.ui.MapView

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.height
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import device.admin.ui.CyanAccent
import device.admin.ui.HideBarsInDialog
import device.admin.ui.RedAcc

// function:LocationNameDialog — asks name + optional description, checks the name, returns both on OK. calls: HideBarsInDialog, onOk, onCancel.
@Composable
fun LocationNameDialog(existing: List<String>, onOk: (String, String) -> Unit, onCancel: () -> Unit) {
    var name by remember { mutableStateOf("") }
    var desc by remember { mutableStateOf("") }
    var err by remember { mutableStateOf("") }
    val fieldColors = OutlinedTextFieldDefaults.colors(
        focusedBorderColor = CyanAccent,
        unfocusedBorderColor = Color.White.copy(alpha = 0.24f),
        focusedTextColor = Color.White,
        unfocusedTextColor = Color.White
    )
    AlertDialog(
        onDismissRequest = onCancel,
        containerColor = Color(0xFF1A1A1A),
        title = { Text("Location reminder", color = Color.White, fontWeight = FontWeight.Bold) },
        text = {
            Column {
                HideBarsInDialog()
                OutlinedTextField(
                    value = name, onValueChange = { name = it; err = "" },
                    placeholder = { Text("Name, e.g. Home", color = Color.White.copy(alpha = 0.38f)) },
                    singleLine = true, colors = fieldColors
                )
                Spacer(Modifier.height(8.dp))
                OutlinedTextField(
                    value = desc, onValueChange = { desc = it },
                    placeholder = { Text("Description (optional)", color = Color.White.copy(alpha = 0.38f)) },
                    colors = fieldColors
                )
                if (err.isNotEmpty()) Text(err, color = RedAcc, fontSize = 12.sp)
            }
        },
        confirmButton = {
            TextButton(onClick = {
                val v = name.trim()
                when {
                    v.isEmpty() -> err = "Name can't be empty"
                    existing.contains(v) -> err = "Name already exists"
                    else -> onOk(v, desc.trim())
                }
            }) { Text("OK", color = CyanAccent, fontWeight = FontWeight.Bold) }
        },
        dismissButton = {
            TextButton(onClick = onCancel) { Text("Cancel", color = Color.White.copy(alpha = 0.54f)) }
        }
    )
}