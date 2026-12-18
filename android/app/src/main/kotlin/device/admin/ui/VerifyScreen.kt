// VerifyScreen.kt — password unlock screen. verifies via AuthBridge before granting access.
// Shows lock icon, password field, and unlock button. cyan accent theme.
package device.admin.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Lock
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color

import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import device.admin.AuthBridge



// function:VerifyScreen — unlock screen with password field. calls AuthBridge.verify, then onUnlock on success. calls: AuthBridge.verify.
@Composable
fun VerifyScreen(onUnlock: (String) -> Unit) {
    var password by remember { mutableStateOf("") }
    var errorMsg by remember { mutableStateOf<String?>(null) }
    var loading by remember { mutableStateOf(false) }

    fun verify() {
        if (loading) return
        loading = true
        errorMsg = null
        val code = AuthBridge.verify(password)
        if (code == 1) {
            onUnlock(password)
        } else {
            errorMsg = when (code) {
                0    -> "Wrong password"
                -1   -> "SecureBox kernel not loaded"
                -2   -> "Crypto self-check failed"
                -3   -> "Write to /proc/sb failed"
                -4   -> "Random source failed"
                else -> "Unknown error ($code)"
            }
            password = ""
            loading = false
        }
    }

    Box(
        modifier = Modifier.fillMaxSize().background(DarkBg),
        contentAlignment = Alignment.Center
    ) {
        Column(
            modifier = Modifier.padding(32.dp),
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.Center
        ) {
            Icon(Icons.Rounded.Lock, contentDescription = null, tint = CyanAccent, modifier = Modifier.size(64.dp))
            Spacer(Modifier.height(16.dp))
            Text("Device Admin", fontSize = 24.sp, fontWeight = FontWeight.Bold, color = Color.White)
            Spacer(Modifier.height(32.dp))
            OutlinedTextField(
                value = password,
                onValueChange = { password = it },
                label = { Text("Master Password") },
                isError = errorMsg != null,
                supportingText = { errorMsg?.let { Text(it, color = Color(0xFFFF5555)) } },
                visualTransformation = PasswordVisualTransformation(),
                keyboardOptions = KeyboardOptions(imeAction = ImeAction.Done),
                keyboardActions = KeyboardActions(onDone = { verify() }),
                modifier = Modifier.fillMaxWidth(),
                colors = OutlinedTextFieldDefaults.colors(
                    focusedBorderColor = CyanAccent,
                    focusedLabelColor = CyanAccent,
                )
            )
            Spacer(Modifier.height(20.dp))
            Button(
                onClick = { verify() },
                enabled = !loading,
                modifier = Modifier.fillMaxWidth().height(50.dp),
                shape = RoundedCornerShape(12.dp),
                colors = ButtonDefaults.buttonColors(containerColor = CyanAccent, contentColor = Color.Black)
            ) {
                if (loading) CircularProgressIndicator(color = Color.Black, modifier = Modifier.size(20.dp), strokeWidth = 2.dp)
                else Text("Unlock", fontWeight = FontWeight.Bold)
            }
        }
    }
}