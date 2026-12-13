// BDLockScreen.kt — UI for per-SSID band lock. Reads current SSID/band/mode
// from BDLock.kt on open, snaps slider to matching mode (0=2.4, 1=free, 2=5).
// Sliding fires setBand on current network. Disconnect/List/Connect via BDLock.
// All logic calls BDLock directly — no MethodChannel.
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
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import device.admin.BDLock
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

// function:BDLockScreen — root scaffold + refresh, owns all state. calls: StatusCard, BandSlider, HelpCard.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun BDLockScreen(onBack: () -> Unit) {
    val scope = rememberCoroutineScope()
    var index by remember { mutableStateOf(1) }
    var loading by remember { mutableStateOf(true) }
    var applying by remember { mutableStateOf(false) }
    var info by remember { mutableStateOf<Map<String, Any>>(emptyMap()) }
    var showSsidSheet by remember { mutableStateOf(false) }
    var ssidList by remember { mutableStateOf<List<String>>(emptyList()) }
    var connectSsid by remember { mutableStateOf<String?>(null) }
    var snackMsg by remember { mutableStateOf<String?>(null) }
    val snackState = remember { SnackbarHostState() }

    // loadInfo — fetches BDLock.getInfo, snaps index to mode
    fun loadInfo() {
        scope.launch(Dispatchers.IO) {
            val m = runCatching { BDLock.getInfo() }.getOrDefault(emptyMap())
            val mode = m["mode"]?.toString() ?: "free"
            withContext(Dispatchers.Main) {
                info = m
                index = when (mode) { "2.4" -> 0; "5" -> 2; else -> 1 }
                loading = false
            }
        }
    }

    // apply — fires setBand, waits 800ms, reloads info
    fun apply(i: Int) {
        val mode = when (i) { 0 -> "2.4"; 2 -> "5"; else -> "free" }
        scope.launch(Dispatchers.IO) {
            withContext(Dispatchers.Main) { index = i; applying = true }
            runCatching { BDLock.setBand(mode) }
            delay(800)
            val m = runCatching { BDLock.getInfo() }.getOrDefault(emptyMap())
            val newMode = m["mode"]?.toString() ?: "free"
            withContext(Dispatchers.Main) {
                info = m
                index = when (newMode) { "2.4" -> 0; "5" -> 2; else -> 1 }
                applying = false
            }
        }
    }

    // disconnect — fires BDLock.disconnectNetwork, waits 800ms, reloads
    fun disconnect() {
        scope.launch(Dispatchers.IO) {
            withContext(Dispatchers.Main) { applying = true }
            runCatching { BDLock.disconnectNetwork() }
            delay(800)
            val m = runCatching { BDLock.getInfo() }.getOrDefault(emptyMap())
            withContext(Dispatchers.Main) { info = m; applying = false }
        }
    }

    // scanAndShow — scans SSIDs, opens sheet
    fun scanAndShow() {
        scope.launch(Dispatchers.IO) {
            withContext(Dispatchers.Main) { applying = true }
            val list = runCatching { BDLock.scanSsids() }.getOrDefault(emptyList())
            withContext(Dispatchers.Main) { ssidList = list; applying = false; showSsidSheet = true }
        }
    }

    LaunchedEffect(Unit) { loadInfo() }
    LaunchedEffect(snackMsg) { snackMsg?.let { snackState.showSnackbar(it); snackMsg = null } }

    // SsidListSheet
    if (showSsidSheet) {
        SsidListSheet(
            ssids = ssidList,
            onDismiss = { showSsidSheet = false },
            onPick = { ssid -> showSsidSheet = false; connectSsid = ssid }
        )
    }

    // PasswordDialog
    connectSsid?.let { ssid ->
        PasswordDialog(
            ssid = ssid,
            savedPass = runCatching { BDLock.loadPassword(ssid) }.getOrDefault(""),
            onDismiss = { connectSsid = null },
            onConnect = { pass ->
                connectSsid = null
                scope.launch(Dispatchers.IO) {
                    withContext(Dispatchers.Main) { applying = true }
                    val ok = runCatching { BDLock.connectNetwork(ssid, pass) }.getOrDefault(false)
                    delay(500)
                    val m = runCatching { BDLock.getInfo() }.getOrDefault(emptyMap())
                    withContext(Dispatchers.Main) {
                        info = m
                        applying = false
                        snackMsg = if (ok) "Connected to $ssid" else "Failed to connect to $ssid"
                    }
                }
            }
        )
    }

    val sliderColors = listOf(CyanAccent, Color(0xFFB0B0B0), Color(0xFFCE93D8))

    Scaffold(
        containerColor = DarkBg,
        snackbarHost = { SnackbarHost(snackState) },
        topBar = {
            TopAppBar(
                title = { Text("Bandwidth Lock", color = Color.White, fontWeight = FontWeight.Bold) },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.Rounded.ArrowBack, null, tint = CyanAccent)
                    }
                },
                actions = {
                    IconButton(onClick = { if (!loading) loadInfo() }) {
                        Icon(Icons.Rounded.Refresh, null, tint = CyanAccent)
                    }
                },
                colors = TopAppBarDefaults.topAppBarColors(containerColor = DarkBg)
            )
        }
    ) { padding ->
        if (loading) {
            Box(Modifier.padding(padding).fillMaxSize(), contentAlignment = Alignment.Center) {
                CircularProgressIndicator(color = CyanAccent)
            }
        } else {
            Column(
                modifier = Modifier
                    .padding(padding)
                    .fillMaxSize()
                    .verticalScroll(rememberScrollState())
                    .padding(20.dp),
                verticalArrangement = Arrangement.spacedBy(24.dp)
            ) {
                StatusCard(
                    info = info,
                    index = index,
                    applying = applying,
                    sliderColors = sliderColors,
                    onDisconnect = { disconnect() },
                    onShowList = { scanAndShow() }
                )
                BandSlider(
                    index = index,
                    applying = applying,
                    sliderColors = sliderColors,
                    onSnap = { apply(it) }
                )
                HelpCard()
            }
        }
    }
}

// function:StatusCard — info card: SSID/Network/Band/Mode rows + action button. calls: InfoRow, SmallPillBtn.
@Composable
fun StatusCard(
    info: Map<String, Any>,
    index: Int,
    applying: Boolean,
    sliderColors: List<Color>,
    onDisconnect: () -> Unit,
    onShowList: () -> Unit
) {
    val ssid = info["ssid"]?.toString() ?: ""
    val netId = info["networkId"]?.toString() ?: ""
    val band = info["band"]?.toString() ?: ""
    val freq = info["freq"]?.toString() ?: ""
    val freqList = info["freqList"]?.toString() ?: ""
    val connected = info["connected"] == true
    val modeLabel = when (index) { 0 -> "Locked to 2.4GHz"; 2 -> "Locked to 5GHz"; else -> "Free" }

    Card(
        shape = RoundedCornerShape(14.dp),
        colors = CardDefaults.cardColors(containerColor = CardBg),
        border = androidx.compose.foundation.BorderStroke(1.dp, sliderColors[index].copy(alpha = 0.4f))
    ) {
        Column(modifier = Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
            InfoRow(label = "SSID", value = ssid.ifEmpty { "—" }, valueColor = Color.White,
                trailing = {
                    Icon(
                        if (connected) Icons.Rounded.CheckCircle else Icons.Rounded.RadioButtonUnchecked,
                        null,
                        tint = if (connected) GreenAcc else Color.White.copy(alpha = 0.2f),
                        modifier = Modifier.size(14.dp)
                    )
                }
            )
            InfoRow(
                label = "Network",
                value = if (netId == "-1") "—" else netId,
                valueColor = Color.White.copy(alpha = 0.7f),
                trailing = {
                    if (applying) {
                        CircularProgressIndicator(modifier = Modifier.size(14.dp), strokeWidth = 2.dp, color = CyanAccent)
                    } else if (connected) {
                        SmallPillBtn("Disconnect", RedAcc, onDisconnect)
                    } else {
                        SmallPillBtn("List", CyanAccent, onShowList)
                    }
                }
            )
            InfoRow(label = "Band", value = "$band ($freq MHz)", valueColor = Color.White.copy(alpha = 0.7f))
            InfoRow(label = "Mode", value = if (applying) "Applying..." else modeLabel, valueColor = sliderColors[index])
            Spacer(Modifier.height(4.dp))
            Text("Locked freqs", color = Color.White.copy(alpha = 0.35f), fontSize = 11.sp, fontWeight = FontWeight.Bold)
            Spacer(Modifier.height(2.dp))
            val trimmed = if (freqList.length > 60) "${freqList.take(60)}…" else freqList
            Text(
                trimmed.ifEmpty { "none" },
                color = Color.White.copy(alpha = 0.5f),
                fontSize = 11.sp,
                fontFamily = FontFamily.Monospace
            )
        }
    }
}

// function:BandSlider — 3-snap slider with 2.4 / Free / 5 labels. calls: onSnap.
@Composable
fun BandSlider(
    index: Int,
    applying: Boolean,
    sliderColors: List<Color>,
    onSnap: (Int) -> Unit
) {
    Column {
        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
            Text("2.4GHz", color = CyanAccent, fontWeight = FontWeight.Bold)
            Text("Free", color = Color.White.copy(alpha = 0.7f), fontWeight = FontWeight.Bold)
            Text("5GHz", color = Color(0xFFCE93D8), fontWeight = FontWeight.Bold)
        }
        Spacer(Modifier.height(8.dp))
        Slider(
            value = index.toFloat(),
            onValueChange = { if (!applying) onSnap(it.toInt()) },
            valueRange = 0f..2f,
            steps = 1,
            enabled = !applying,
            colors = SliderDefaults.colors(
                thumbColor = sliderColors[index],
                activeTrackColor = sliderColors[index],
                inactiveTrackColor = Color.White.copy(alpha = 0.1f)
            )
        )
    }
}

// function:HelpCard — static help text box. calls: nothing.
@Composable
fun HelpCard() {
    Card(
        shape = RoundedCornerShape(12.dp),
        colors = CardDefaults.cardColors(containerColor = Color(0xFF141414)),
        border = androidx.compose.foundation.BorderStroke(1.dp, Color.White.copy(alpha = 0.08f))
    ) {
        Text(
            "Lock applies to the network you are connected to right now.\n" +
            "Switch Wi-Fi, reopen this page, slide again for the new network.\n" +
            "Uses wpa_cli freq_list on the current network id.",
            color = Color.White.copy(alpha = 0.5f),
            fontSize = 12.sp,
            lineHeight = 18.sp,
            modifier = Modifier.padding(14.dp)
        )
    }
}

// function:SsidListSheet — bottom sheet listing scanned SSIDs, tap to pick. calls: onPick.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun SsidListSheet(ssids: List<String>, onDismiss: () -> Unit, onPick: (String) -> Unit) {
    ModalBottomSheet(onDismissRequest = onDismiss, containerColor = CardBg) {
        Column(modifier = Modifier.padding(bottom = 24.dp).heightIn(max = 400.dp)) {
            Text("Available Networks", color = Color.White, fontWeight = FontWeight.Bold,
                modifier = Modifier.padding(horizontal = 16.dp, vertical = 8.dp))
            if (ssids.isEmpty()) {
                Text("No networks found", color = Color.Gray, modifier = Modifier.padding(16.dp))
            } else {
                ssids.forEach { ssid ->
                    SheetItem(ssid) { onPick(ssid) }
                }
            }
        }
    }
}

// function:PasswordDialog — password input prefilled from saved creds, fires onConnect. calls: onConnect.
@Composable
fun PasswordDialog(ssid: String, savedPass: String, onDismiss: () -> Unit, onConnect: (String) -> Unit) {
    var pass by remember { mutableStateOf(savedPass) }
    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = CardBg,
        title = { Text(ssid, color = Color.White, fontSize = 16.sp) },
        text = {
            OutlinedTextField(
                value = pass,
                onValueChange = { pass = it },
                placeholder = { Text("Password", color = Color.White.copy(alpha = 0.35f)) },
                visualTransformation = androidx.compose.ui.text.input.PasswordVisualTransformation(),
                colors = OutlinedTextFieldDefaults.colors(
                    focusedBorderColor = CyanAccent,
                    unfocusedBorderColor = Color.Gray,
                    focusedTextColor = Color.White,
                    unfocusedTextColor = Color.White
                )
            )
        },
        confirmButton = {
            TextButton(onClick = { if (pass.isNotEmpty()) onConnect(pass) }) {
                Text("Connect", color = CyanAccent, fontWeight = FontWeight.Bold)
            }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } }
    )
}

// function:InfoRow — label + value row with optional trailing widget. calls: nothing.
@Composable
fun InfoRow(label: String, value: String, valueColor: Color, trailing: (@Composable () -> Unit)? = null) {
    Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Text(label, color = Color.White.copy(alpha = 0.35f), fontSize = 12.sp,
            modifier = Modifier.width(72.dp))
        Row(modifier = Modifier.weight(1f), verticalAlignment = Alignment.CenterVertically) {
            Text(value, color = valueColor, fontSize = 13.sp, fontWeight = FontWeight.SemiBold,
                modifier = Modifier.weight(1f))
            trailing?.let { Spacer(Modifier.width(8.dp)); it() }
        }
    }
}

// function:SmallPillBtn — tiny outlined pill button with label. calls: onClick.
@Composable
fun SmallPillBtn(label: String, color: Color, onClick: () -> Unit) {
    Surface(
        onClick = onClick,
        shape = RoundedCornerShape(8.dp),
        color = color.copy(alpha = 0.15f),
        border = androidx.compose.foundation.BorderStroke(1.dp, color.copy(alpha = 0.5f))
    ) {
        Text(label, color = color, fontSize = 11.sp, fontWeight = FontWeight.Bold,
            modifier = Modifier.padding(horizontal = 10.dp, vertical = 4.dp))
    }
}