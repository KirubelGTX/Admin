// HotspotDevicesScreen.kt — page listing devices connected to the hotspot with their MACs.
// Reloads the last known MAC list every 2s while the page is open.
package device.admin.ui

import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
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
import kotlinx.coroutines.delay

// function:HotspotDevicesScreen — top bar + one MAC card per device, reloads every 2s. calls: HotspotManager.getConnectedMacs.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun HotspotDevicesScreen(onBack: () -> Unit) {
    val teal = Color(0xFFA7FFEB)
    var macs by remember { mutableStateOf(HotspotManager.getConnectedMacs()) }

    LaunchedEffect(Unit) {
        while (true) {
            macs = HotspotManager.getConnectedMacs()
            delay(2000)
        }
    }

    Scaffold(
        containerColor = DarkBg,
        topBar = {
            TopAppBar(
                title = { Text("Hotspot Devices", fontWeight = FontWeight.Bold) },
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
        if (macs.isEmpty()) {
            Box(Modifier.padding(padding).fillMaxSize(), contentAlignment = Alignment.Center) {
                Text("No devices connected", color = Color.White.copy(alpha = 0.5f), fontSize = 16.sp)
            }
        } else {
            Column(
                modifier = Modifier
                    .padding(padding)
                    .fillMaxSize()
                    .verticalScroll(rememberScrollState())
                    .padding(24.dp),
                verticalArrangement = Arrangement.spacedBy(16.dp)
            ) {
                macs.forEach { mac ->
                    Card(
                        shape = RoundedCornerShape(14.dp),
                        colors = CardDefaults.cardColors(containerColor = CardBg),
                        border = androidx.compose.foundation.BorderStroke(1.dp, teal.copy(alpha = 0.4f)),
                        modifier = Modifier.fillMaxWidth()
                    ) {
                        Row(
                            Modifier.padding(horizontal = 20.dp, vertical = 16.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Icon(Icons.Rounded.Router, contentDescription = null, tint = teal)
                            Spacer(Modifier.width(12.dp))
                            Text(mac, fontWeight = FontWeight.Bold, color = Color.White, fontSize = 16.sp)
                        }
                    }
                }
            }
        }
    }
}