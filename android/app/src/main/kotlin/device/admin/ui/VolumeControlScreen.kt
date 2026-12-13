// VolumeControlScreen.kt — UI for volume, DND, and vibration control.
// Volume slider reads/sets STREAM_MUSIC via VolumeController.
// DND toggle reads/sets system DND via VolumeController.
// Vibrate card accepts decimal seconds and fires VolumeController.vibrate.
package device.admin.ui

import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import device.admin.VolumeController
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

// function:VolumeControlScreen — volume slider + DND toggle + vibrate card screen. calls: VolumeController.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun VolumeControlScreen(onBack: () -> Unit) {
    val scope = rememberCoroutineScope()

    var volume    by remember { mutableStateOf(0) }
    var maxVolume by remember { mutableStateOf(15) }
    var dnd       by remember { mutableStateOf(false) }
    var loading   by remember { mutableStateOf(true) }
    var vibrateInput by remember { mutableStateOf("") }

    // load volume + DND state on open
    LaunchedEffect(Unit) {
        withContext(Dispatchers.IO) {
            val vol = VolumeController.getVolume()
            val max = VolumeController.getMaxVolume()
            val d   = VolumeController.getDnd()
            withContext(Dispatchers.Main) {
                volume    = vol
                maxVolume = max
                dnd       = d
                loading   = false
            }
        }
    }

    Scaffold(
        containerColor = DarkBg,
        topBar = {
            TopAppBar(
                title = { Text("Volume", fontWeight = FontWeight.Bold) },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.Rounded.ArrowBack, contentDescription = "Back", tint = Color.White)
                    }
                },
                colors = TopAppBarDefaults.topAppBarColors(
                    containerColor = DarkBg,
                    titleContentColor = Color.White
                )
            )
        }
    ) { padding ->
        if (loading) {
            Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
                CircularProgressIndicator(color = Color(0xFFFFD740))
            }
        } else {
            Column(
                modifier = Modifier
                    .padding(padding)
                    .fillMaxSize()
                    .verticalScroll(rememberScrollState())
                    .padding(24.dp),
                verticalArrangement = Arrangement.spacedBy(20.dp)
            ) {

                // — Volume card —
                Card(
                    shape = RoundedCornerShape(14.dp),
                    colors = CardDefaults.cardColors(containerColor = CardBg),
                    border = androidx.compose.foundation.BorderStroke(1.dp, Color(0xFFFFD740).copy(alpha = 0.4f))
                ) {
                    Column(Modifier.padding(20.dp)) {
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Icon(Icons.Rounded.VolumeUp, contentDescription = null, tint = Color(0xFFFFD740))
                            Spacer(Modifier.width(10.dp))
                            Text("System Volume", fontWeight = FontWeight.Bold, color = Color.White, fontSize = 16.sp)
                            Spacer(Modifier.weight(1f))
                            Text("$volume / $maxVolume", color = Color.White.copy(alpha = 0.5f), fontSize = 14.sp)
                        }
                        Spacer(Modifier.height(12.dp))
                        Slider(
                            value = volume.toFloat(),
                            onValueChange = { v ->
                                volume = v.toInt()
                                scope.launch { withContext(Dispatchers.IO) { VolumeController.setVolume(v.toInt()) } }
                            },
                            valueRange = 0f..maxVolume.toFloat(),
                            steps = maxVolume - 1,
                            colors = SliderDefaults.colors(
                                thumbColor = Color(0xFFFFD740),
                                activeTrackColor = Color(0xFFFFD740),
                                inactiveTrackColor = Color.White.copy(alpha = 0.12f)
                            )
                        )
                    }
                }

                // — DND card —
                Card(
                    shape = RoundedCornerShape(14.dp),
                    colors = CardDefaults.cardColors(containerColor = CardBg),
                    border = androidx.compose.foundation.BorderStroke(1.dp, RedAcc.copy(alpha = 0.4f))
                ) {
                    Row(
                        Modifier.padding(horizontal = 20.dp, vertical = 16.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Icon(Icons.Rounded.DoNotDisturbOn, contentDescription = null, tint = RedAcc)
                        Spacer(Modifier.width(10.dp))
                        Text("Do Not Disturb", fontWeight = FontWeight.Bold, color = Color.White, fontSize = 16.sp)
                        Spacer(Modifier.weight(1f))
                        Switch(
                            checked = dnd,
                            onCheckedChange = { v ->
                                dnd = v
                                scope.launch { withContext(Dispatchers.IO) { VolumeController.setDnd(v) } }
                            },
                            colors = SwitchDefaults.colors(
                                checkedThumbColor = RedAcc,
                                checkedTrackColor = RedAcc.copy(alpha = 0.4f)
                            )
                        )
                    }
                }

                // — Vibrate card —
                Card(
                    shape = RoundedCornerShape(14.dp),
                    colors = CardDefaults.cardColors(containerColor = CardBg),
                    border = androidx.compose.foundation.BorderStroke(1.dp, CyanAccent.copy(alpha = 0.4f))
                ) {
                    Column(Modifier.padding(20.dp)) {
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Icon(Icons.Rounded.Vibration, contentDescription = null, tint = CyanAccent)
                            Spacer(Modifier.width(10.dp))
                            Text("Vibrate", fontWeight = FontWeight.Bold, color = Color.White, fontSize = 16.sp)
                        }
                        Spacer(Modifier.height(12.dp))
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            OutlinedTextField(
                                value = vibrateInput,
                                onValueChange = { vibrateInput = it },
                                modifier = Modifier.weight(1f),
                                placeholder = { Text("seconds e.g. 1.5", color = Color.White.copy(alpha = 0.3f)) },
                                keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Decimal),
                                singleLine = true,
                                colors = OutlinedTextFieldDefaults.colors(
                                    focusedBorderColor = CyanAccent,
                                    unfocusedBorderColor = Color.White.copy(alpha = 0.2f),
                                    focusedTextColor = Color.White,
                                    unfocusedTextColor = Color.White,
                                    cursorColor = CyanAccent
                                )
                            )
                            Spacer(Modifier.width(12.dp))
                            Button(
                                onClick = {
                                    val secs = vibrateInput.toDoubleOrNull() ?: return@Button
                                    scope.launch { withContext(Dispatchers.IO) { VolumeController.vibrate(secs) } }
                                },
                                colors = ButtonDefaults.buttonColors(containerColor = CyanAccent),
                                shape = RoundedCornerShape(10.dp)
                            ) {
                                Text("Start", color = Color.Black, fontWeight = FontWeight.Bold)
                            }
                        }
                    }
                }
            }
        }
    }
}