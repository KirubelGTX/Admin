// EnforcementScreen.kt — UI for hotspot enforce flag. one toggle: reads current
// HotspotManager.enforceHotspot on open, flips it live via the switch.
// calls: HotspotManager.
package device.admin.ui

import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import device.admin.HotspotManager
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

// function:EnforcementScreen — one toggle card for HotspotManager.enforceHotspot. calls: HotspotManager.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun EnforcementScreen(onBack: () -> Unit) {
    val scope = rememberCoroutineScope()
    var enforceOn by remember { mutableStateOf(false) }
    var loading by remember { mutableStateOf(true) }

    LaunchedEffect(Unit) {
        withContext(Dispatchers.IO) {
            val v = HotspotManager.enforceHotspot
            withContext(Dispatchers.Main) {
                enforceOn = v
                loading = false
            }
        }
    }

    Scaffold(
        containerColor = DarkBg,
        topBar = {
            TopAppBar(
                title = { Text("Enforcement", fontWeight = FontWeight.Bold) },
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
            Box(Modifier.padding(padding).fillMaxSize(), contentAlignment = Alignment.Center) {
                CircularProgressIndicator(color = Color(0xFF69FF47))
            }
        } else {
            Column(
                modifier = Modifier.padding(padding).fillMaxSize().padding(24.dp)
            ) {
                Card(
                    shape = RoundedCornerShape(14.dp),
                    colors = CardDefaults.cardColors(containerColor = CardBg),
                    border = androidx.compose.foundation.BorderStroke(1.dp, Color(0xFF69FF47).copy(alpha = 0.4f))
                ) {
                    Row(
                        Modifier.padding(horizontal = 20.dp, vertical = 16.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Icon(Icons.Rounded.WifiTethering, contentDescription = null, tint = Color(0xFF69FF47))
                        Spacer(Modifier.width(10.dp))
                        Text("Enforce Hotspot", fontWeight = FontWeight.Bold, color = Color.White, fontSize = 16.sp)
                        Spacer(Modifier.weight(1f))
                        Switch(
                            checked = enforceOn,
                            onCheckedChange = { v ->
                                enforceOn = v
                                scope.launch { withContext(Dispatchers.IO) { HotspotManager.enforceHotspot = v } }
                            },
                            colors = SwitchDefaults.colors(
                                checkedThumbColor = Color(0xFF69FF47),
                                checkedTrackColor = Color(0xFF69FF47).copy(alpha = 0.4f)
                            )
                        )
                    }
                }
            }
        }
    }
}