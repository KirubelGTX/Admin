// ConnectionsScreen.kt — wireless ADB debug screen. toggle, ip/port, pair,
// paired devices list, Connection Trial + ADB Devices dialog. mirrors Flutter ConnectionsPage.
package device.admin.ui

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import device.admin.ConnectionsManager
import device.admin.HotspotManager
import device.admin.DaemonSocket
import device.admin.LogStore
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

// function:ConnectionsScreen — wireless ADB screen. calls: ConnectionsManager.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun ConnectionsScreen(onBack: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val snackbarHostState = remember { SnackbarHostState() }

    var debugOn by remember { mutableStateOf(false) }
    var usbDebugOn by remember { mutableStateOf(false) }
    var ip by remember { mutableStateOf("—") }
    var port by remember { mutableStateOf(0) }
    var pairedDevices by remember { mutableStateOf<List<Map<String, String>>>(emptyList()) }
    var showPairDialog by remember { mutableStateOf(false) }
    var pairingCode by remember { mutableStateOf("Waiting...") }
    var showAdbDialog by remember { mutableStateOf(false) }
    var adbDevices by remember { mutableStateOf<List<String>?>(null) }
    var showDisconnectDevice by remember { mutableStateOf<Map<String, String>?>(null) }
    var connMode by remember { mutableStateOf("...") }
    var showSwitchSheet by remember { mutableStateOf(false) }
    var switching by remember { mutableStateOf(false) }
    var showLocalPicker by remember { mutableStateOf(false) }

    fun loadStatus() {
        scope.launch {
            withContext(Dispatchers.IO) {
                debugOn = ConnectionsManager.isWirelessDebugOn(context)
                usbDebugOn = ConnectionsManager.isUsbDebugOn(context)
                ip = ConnectionsManager.getIpAddress(context) ?: "—"
                port = ConnectionsManager.getPort()
                pairedDevices = ConnectionsManager.getPairedDevices()
            }
        }
    }

    // connMode listener — catches raw STATUS/SWITCHR replies from command socket
    DisposableEffect(Unit) {
        val cb: (String) -> Unit = { msg ->
            val t = msg.trim().removePrefix("📡 ").trim()
            when {
                t == "NAPPING" || t == "LAN" || t == "USB" || t == "WAN" -> connMode = t
                t == "SWITCHR WAN" -> { connMode = "WAN"; switching = false }
                t == "SWITCHR USB" -> { connMode = "USB"; switching = false }
                t == "SWITCHR LOCAL" -> { connMode = "LAN"; switching = false }
                t == "SWITCHR FAIL" -> {
                    switching = false
                    scope.launch { snackbarHostState.showSnackbar("SWITCHR failed") }
                }
            }
        }
        LogStore.addListener(cb)
        scope.launch(Dispatchers.IO) { DaemonSocket.sendCommand("STATUS") }
        onDispose { LogStore.removeListener(cb) }
    }

    // register broadcast receiver for live paired device updates
    DisposableEffect(Unit) {
        val receiver = object : BroadcastReceiver() {
            override fun onReceive(ctx: Context, intent: Intent) {
                when (intent.action) {
                    "com.android.server.adb.WIRELESS_DEBUG_PAIRING_RESULT" -> {
                        val status = intent.getIntExtra("status", 0)
                        when (status) {
                            3 -> pairingCode = intent.getStringExtra("pairing_code") ?: ""
                            4, 1 -> { showPairDialog = false; loadStatus() }
                            0, 2 -> { showPairDialog = false }
                        }
                    }
                    else -> scope.launch(Dispatchers.IO) {
                        pairedDevices = ConnectionsManager.getPairedDevices()
                    }
                }
            }
        }
        val filter = IntentFilter().apply {
            addAction("android.debug.action.WIRELESS_DEBUG_PAIRED_DEVICES_ACTION")
            addAction("com.android.server.adb.WIRELESS_DEBUG_STATUS")
            addAction("com.android.server.adb.WIRELESS_DEBUG_PAIRING_RESULT")
        }
        context.registerReceiver(receiver, filter, Context.RECEIVER_EXPORTED)
        ConnectionsManager.startDeviceDetection(context)
        loadStatus()
        onDispose {
            context.unregisterReceiver(receiver)
            ConnectionsManager.stopDeviceDetection(context)
        }
    }

    // wdd devices listener from LogStore
    DisposableEffect(showAdbDialog) {
        if (!showAdbDialog) return@DisposableEffect onDispose {}
        val cb: (String) -> Unit = { msg ->
            if (msg.startsWith("wdd:")) {
                adbDevices = msg.removePrefix("wdd:").split(",").filter { it.isNotBlank() }
            }
        }
        LogStore.addListener(cb)
        onDispose { LogStore.removeListener(cb) }
    }

    // pairing dialog
    if (showPairDialog) {
        AlertDialog(
            onDismissRequest = { },
            containerColor = CardBg,
            title = { Text("Pair with device", color = Color.White) },
            text = {
                Column {
                    Text("IP address: $ip", color = Color(0xFFAAAAAA))
                    Spacer(Modifier.height(8.dp))
                    Text("Port: $port", color = Color(0xFFAAAAAA))
                    Spacer(Modifier.height(8.dp))
                    Text("Pairing code:", color = Color(0xFFAAAAAA))
                    Text(pairingCode, color = CyanAccent, fontSize = 28.sp, fontWeight = FontWeight.Bold, letterSpacing = 4.sp)
                    Spacer(Modifier.height(8.dp))
                    Text("Enter this code on the other device", color = Color(0xFF888888), fontSize = 12.sp)
                }
            },
            confirmButton = {
                TextButton(onClick = {
                    ConnectionsManager.disablePairing()
                    showPairDialog = false
                    loadStatus()
                }) { Text("Done", color = CyanAccent) }
            }
        )
    }

    // disconnect dialog
    showDisconnectDevice?.let { device ->
        AlertDialog(
            onDismissRequest = { showDisconnectDevice = null },
            containerColor = CardBg,
            title = { Text("Disconnect device?", color = Color.White) },
            text = { Text("Disconnect ${device["name"] ?: device["guid"] ?: "this device"}?", color = Color(0xFFAAAAAA)) },
            confirmButton = {
                TextButton(onClick = {
                    scope.launch(Dispatchers.IO) {
                        ConnectionsManager.unpairDevice(device["guid"] ?: "")
                        loadStatus()
                    }
                    showDisconnectDevice = null
                }) { Text("Yes", color = Color(0xFFFF5252), fontWeight = FontWeight.Bold) }
            },
            dismissButton = {
                TextButton(onClick = { showDisconnectDevice = null }) { Text("No") }
            }
        )
    }

    // adb devices dialog
    if (showAdbDialog) {
        AlertDialog(
            onDismissRequest = { showAdbDialog = false },
            containerColor = CardBg,
            title = { Text(if (adbDevices == null) "ADB DEVICES" else "ADB Devices (${adbDevices!!.size})", color = Color.White) },
            text = {
                if (adbDevices == null) {
                    Column(horizontalAlignment = Alignment.CenterHorizontally, modifier = Modifier.fillMaxWidth()) {
                        CircularProgressIndicator(color = CyanAccent)
                        Spacer(Modifier.height(16.dp))
                        Text("Waiting for PC response...", color = Color(0xFFAAAAAA))
                    }
                } else if (adbDevices!!.isEmpty()) {
                    Text("Ghost Town", color = Color(0xFF888888), fontSize = 20.sp)
                } else {
                    LazyColumn {
                        items(adbDevices!!) { dev ->
                            val parts = dev.split(":")
                            val devIp = parts.getOrElse(0) { dev }
                            val devPort = parts.getOrElse(1) { "" }
                            ListItem(
                                headlineContent = { Text(dev, color = Color.White) },
                                leadingContent = { Icon(Icons.Rounded.Smartphone, null, tint = Color.White) },
                                trailingContent = {
                                    IconButton(onClick = {
                                        scope.launch(Dispatchers.IO) { DaemonSocket.sendMessage("cm:adb|AA:LA|yeet:$devIp:$devPort") }
                                    }) { Icon(Icons.Rounded.Close, null, tint = Color(0xFFFF5252)) }
                                },
                                colors = ListItemDefaults.colors(containerColor = Color.Transparent)
                            )
                        }
                    }
                }
            },
            confirmButton = {
                Column {
                    Button(
                        onClick = {
                        scope.launch(Dispatchers.IO) { DaemonSocket.sendMessage("cm:adb|AA:LA|oblivion") }
                        adbDevices = null
                        scope.launch {
                            kotlinx.coroutines.delay(1500)
                            withContext(Dispatchers.IO) { DaemonSocket.sendMessage("cm:adb|AA:LA|list_request") }
                        }
                        scope.launch { snackbarHostState.showSnackbar("☠️ Oblivion sent") }
                        },
                        colors = ButtonDefaults.buttonColors(containerColor = Color(0xFF4A148C))
                    ) { Text("OBLIVION", color = Color.White) }
                    TextButton(onClick = { showAdbDialog = false }) { Text("OK") }
                }
            }
        )
    }

    if (showLocalPicker) {
        ModalBottomSheet(onDismissRequest = { showLocalPicker = false }, containerColor = CardBg) {
            val macs = HotspotManager.getConnectedMacs()
            Column(Modifier.padding(16.dp)) {
                Text("Pick device", color = Color.White, fontWeight = FontWeight.Bold)
                Spacer(Modifier.height(8.dp))
                if (macs.isEmpty()) {
                    Text("No devices connected", color = Color(0xFF888888))
                }
                macs.forEach { mac ->
                    ListItem(
                        headlineContent = { Text(mac, color = Color.White) },
                        modifier = Modifier.clickable {
                            showLocalPicker = false
                            switching = true
                            scope.launch(Dispatchers.IO) {
                                val own = ConnectionsManager.getOwnApMac() ?: ""
                                DaemonSocket.sendCommand("SWITCH LOCAL \"ap0\" $own $mac")
                            }
                        },
                        colors = ListItemDefaults.colors(containerColor = Color.Transparent)
                    )
                }
            }
        }
    }

    if (switching) {
        Dialog(onDismissRequest = {}) {
            Box(Modifier.size(80.dp).background(CardBg, RoundedCornerShape(12.dp)), contentAlignment = Alignment.Center) {
                CircularProgressIndicator(color = CyanAccent)
            }
        }
    }

    if (showSwitchSheet) {
        val options = if (connMode == "NAPPING") listOf("WAN", "USB", "LOCAL")
                      else listOf("WAN", "USB", "LOCAL").filter { it != connMode }
        ModalBottomSheet(onDismissRequest = { showSwitchSheet = false }, containerColor = CardBg) {
            Column(Modifier.padding(16.dp)) {
                options.forEach { opt ->
                    ListItem(
                        headlineContent = { Text(opt, color = Color.White) },
                        modifier = Modifier.clickable {
                            showSwitchSheet = false
                            if (opt == "WAN" || opt == "USB") {
                                switching = true
                                scope.launch(Dispatchers.IO) { DaemonSocket.sendCommand("SWITCH $opt") }
                            } else if (opt == "LOCAL") {
                                showLocalPicker = true
                            }
                        },
                        colors = ListItemDefaults.colors(containerColor = Color.Transparent)
                    )
                }
            }
        }
    }

    Scaffold(
        containerColor = DarkBg,
        snackbarHost = { SnackbarHost(snackbarHostState) },
        topBar = {
            TopAppBar(
                title = { Text("Wireless debugging", fontWeight = FontWeight.Bold) },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.Rounded.ArrowBack, null, tint = Color.White)
                    }
                },
                colors = TopAppBarDefaults.topAppBarColors(containerColor = DarkBg, titleContentColor = Color.White)
            )
        }
    ) { padding ->
        LazyColumn(
            modifier = Modifier.padding(padding).fillMaxSize(),
            contentPadding = PaddingValues(16.dp)
        ) {
            // usb debugging toggle
            item {
                Row(
                    modifier = Modifier.fillMaxWidth().padding(vertical = 8.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Text("USB debugging", color = Color.White, modifier = Modifier.weight(1f))
                    Switch(
                        checked = usbDebugOn,
                        onCheckedChange = { v ->
                            scope.launch(Dispatchers.IO) {
                                ConnectionsManager.setUsbDebug(context, v)
                                kotlinx.coroutines.delay(500)
                                loadStatus()
                            }
                        },
                        colors = SwitchDefaults.colors(checkedThumbColor = CyanAccent, checkedTrackColor = CyanAccent.copy(alpha = 0.4f))
                    )
                }
                HorizontalDivider(color = Color.White.copy(alpha = 0.08f))
            }

            // toggle
            item {
                Row(
                    modifier = Modifier.fillMaxWidth().padding(vertical = 8.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Text("Use wireless debugging", color = Color.White, modifier = Modifier.weight(1f))
                    Switch(
                        checked = debugOn,
                        onCheckedChange = { v ->
                            scope.launch(Dispatchers.IO) {
                                ConnectionsManager.setWirelessDebug(context, v)
                                kotlinx.coroutines.delay(500)
                                loadStatus()
                            }
                        },
                        colors = SwitchDefaults.colors(checkedThumbColor = CyanAccent, checkedTrackColor = CyanAccent.copy(alpha = 0.4f))
                    )
                }
                HorizontalDivider(color = Color.White.copy(alpha = 0.08f))
            }

            // ip + port card
            item {
                Spacer(Modifier.height(12.dp))
                Box(
                    modifier = Modifier.fillMaxWidth()
                        .background(CardBg, RoundedCornerShape(12.dp))
                        .padding(16.dp)
                ) {
                    Column {
                        Text("IP address & Port", color = CyanAccent, fontWeight = FontWeight.Bold)
                        Spacer(Modifier.height(6.dp))
                        Text("$ip:$port", color = Color.White, fontSize = 16.sp)
                    }
                }
                Spacer(Modifier.height(12.dp))
            }

            // pair button
            item {
                ListItem(
                    headlineContent = { Text("Pair device with pairing code", color = Color.White) },
                    leadingContent = { Icon(Icons.Rounded.QrCode, null, tint = CyanAccent) },
                    trailingContent = { Icon(Icons.Rounded.ChevronRight, null, tint = Color.White) },
                    modifier = Modifier.background(CardBg, RoundedCornerShape(12.dp)).clickable {
                        pairingCode = "Waiting..."
                        ConnectionsManager.enablePairingCode()
                        showPairDialog = true
                    },
                    colors = ListItemDefaults.colors(containerColor = Color.Transparent)
                )
                Spacer(Modifier.height(20.dp))
            }

            // paired devices header
            item {
                Text("Paired devices", color = Color.White, fontWeight = FontWeight.Bold, fontSize = 16.sp)
                Spacer(Modifier.height(8.dp))
            }

            if (pairedDevices.isEmpty()) {
                item { Text("No paired devices", color = Color(0xFF888888)) }
            } else {
                items(pairedDevices) { device ->
                    val connected = device["connected"] == "true"
                    ListItem(
                        headlineContent = { Text(device["name"] ?: "", color = Color.White) },
                        supportingContent = { Text(device["guid"] ?: "", color = Color(0xFF888888)) },
                        leadingContent = {
                            Icon(Icons.Rounded.Smartphone, null, tint = if (connected) Color(0xFF69FF47) else Color.Gray)
                        },
                        trailingContent = {
                            Icon(Icons.Rounded.Circle, null, tint = if (connected) Color(0xFF69FF47) else Color.Gray, modifier = Modifier.size(10.dp))
                        },
                        modifier = Modifier.background(CardBg, RoundedCornerShape(12.dp)).clickable { showDisconnectDevice = device },
                        colors = ListItemDefaults.colors(containerColor = Color.Transparent)
                    )
                    Spacer(Modifier.height(6.dp))
                }
            }

            // Connection Trial + ADB Devices buttons
            item {
                Spacer(Modifier.height(20.dp))
                Button(
                    onClick = {
                        scope.launch(Dispatchers.IO) { DaemonSocket.sendMessage("cm:adb|AA:LA|connect_request:$ip:$port") }
                        scope.launch { snackbarHostState.showSnackbar("Connection Trial sent to PC") }
                    },
                    modifier = Modifier.fillMaxWidth(),
                    shape = RoundedCornerShape(5.dp),
                    colors = ButtonDefaults.buttonColors(containerColor = Color(0xFFB71C1C))
                ) { Text("Connection Trial", color = Color.White) }
                Spacer(Modifier.height(12.dp))
                Button(
                    onClick = {
                        adbDevices = null
                        showAdbDialog = true
                        scope.launch(Dispatchers.IO) { DaemonSocket.sendMessage("cm:adb|AA:LA|list_request") }
                    },
                    modifier = Modifier.fillMaxWidth(),
                    shape = RoundedCornerShape(5.dp),
                    colors = ButtonDefaults.buttonColors(containerColor = Color(0xFFB71C1C))
                ) { Text("ADB DEVICES", color = Color.White) }
                Spacer(Modifier.height(20.dp))
                Box(
                    modifier = Modifier.fillMaxWidth()
                        .background(CardBg, RoundedCornerShape(12.dp))
                        .padding(16.dp)
                ) {
                    Column {
                        Text("Connection", color = CyanAccent, fontWeight = FontWeight.Bold)
                        Spacer(Modifier.height(6.dp))
                        Text(connMode, color = Color.White, fontSize = 16.sp)
                    }
                }
                Spacer(Modifier.height(12.dp))
                Button(
                    onClick = { showSwitchSheet = true },
                    modifier = Modifier.fillMaxWidth(),
                    shape = RoundedCornerShape(5.dp),
                    colors = ButtonDefaults.buttonColors(containerColor = CyanAccent)
                ) { Text("Switch Mode", color = Color.Black) }
            }
        }
    }
}