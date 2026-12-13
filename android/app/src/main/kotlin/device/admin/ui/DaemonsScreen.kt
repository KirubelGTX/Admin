// DaemonsScreen.kt — Daemons screen UI. Loads daemon names from Daemons.parseNames()
// on launch. Long-press a row to get Stop/Start/Restart bottom sheet.
// Each action calls the matching Daemons helper and shows a snackbar reply.
// Refresh icon in top bar re-reads the list. All logic lives in Daemons.kt.
package device.admin.ui

import androidx.compose.foundation.border
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.RestartAlt
import androidx.compose.material.icons.filled.Stop
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import device.admin.Daemons
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext



// function:DaemonsScreen — root composable, owns state + scaffold. calls: DaemonList, loadDaemons.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun DaemonsScreen(onBack: () -> Unit) {
    val scope = rememberCoroutineScope()
    val snackbarHost = remember { SnackbarHostState() }
    var daemons by remember { mutableStateOf<List<String>>(emptyList()) }
    var loading by remember { mutableStateOf(true) }
    var selected by remember { mutableStateOf<String?>(null) }

    // function:loadDaemons — bg fetch of daemon names, updates state. calls: Daemons.parseNames.
    fun loadDaemons() {
        scope.launch {
            loading = true
            daemons = withContext(Dispatchers.IO) { Daemons.parseNames() }
            loading = false
        }
    }

    // function:runAction — bg start/stop/restart, shows snackbar reply. calls: Daemons helpers.
    fun runAction(action: String, name: String) {
        scope.launch {
            val reply = withContext(Dispatchers.IO) {
                when (action) {
                    "start"   -> Daemons.startDaemon(name)
                    "stop"    -> Daemons.stopDaemon(name)
                    "restart" -> Daemons.restartDaemon(name)
                    else      -> "(unknown action)"
                }
            }
            snackbarHost.showSnackbar("${action.uppercase()} $name → $reply")
        }
    }

    LaunchedEffect(Unit) { loadDaemons() }

    if (selected != null) {
        // function:ActionSheet — bottom sheet with Stop/Start/Restart for selected daemon. calls: runAction.
        ModalBottomSheet(
            onDismissRequest = { selected = null },
            containerColor = Color(0xFF141414),
            shape = RoundedCornerShape(topStart = 20.dp, topEnd = 20.dp)
        ) {
            Text(
                text = selected!!,
                color = Color.White,
                fontWeight = FontWeight.Bold,
                fontSize = 14.sp,
                modifier = Modifier.padding(14.dp)
            )
            ListItem(
                headlineContent = { Text("Start", color = Color.White) },
                leadingContent = { Icon(Icons.Default.PlayArrow, null, tint = Color(0xFF69FF47)) },
                colors = ListItemDefaults.colors(containerColor = Color(0xFF141414)),
                modifier = Modifier.pointerInput(Unit) {
                    detectTapGestures { selected?.let { runAction("start", it); selected = null } }
                }
            )
            ListItem(
                headlineContent = { Text("Stop", color = Color.White) },
                leadingContent = { Icon(Icons.Default.Stop, null, tint = Color(0xFFFF5252)) },
                colors = ListItemDefaults.colors(containerColor = Color(0xFF141414)),
                modifier = Modifier.pointerInput(Unit) {
                    detectTapGestures { selected?.let { runAction("stop", it); selected = null } }
                }
            )
            ListItem(
                headlineContent = { Text("Restart", color = Color.White) },
                leadingContent = { Icon(Icons.Default.RestartAlt, null, tint = Color(0xFFFFAB40)) },
                colors = ListItemDefaults.colors(containerColor = Color(0xFF141414)),
                modifier = Modifier.pointerInput(Unit) {
                    detectTapGestures { selected?.let { runAction("restart", it); selected = null } }
                }
            )
            Spacer(Modifier.height(16.dp))
        }
    }

    Scaffold(
        containerColor = DarkBg,
        snackbarHost = { SnackbarHost(snackbarHost) },
        topBar = {
            TopAppBar(
                title = { Text("Daemons", fontWeight = FontWeight.Bold) },
                colors = TopAppBarDefaults.topAppBarColors(
                    containerColor = DarkBg,
                    titleContentColor = Color.White
                ),
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back", tint = Color.White)
                    }
                },
                actions = {
                    IconButton(onClick = { loadDaemons() }) {
                        Icon(Icons.Default.Refresh, contentDescription = "Reload", tint = CyanAccent)
                    }
                }
            )
        }
    ) { padding ->
        Box(Modifier.fillMaxSize().padding(padding)) {
            when {
                loading -> CircularProgressIndicator(
                    color = CyanAccent,
                    modifier = Modifier.align(Alignment.Center)
                )
                daemons.isEmpty() -> Text(
                    "No daemons in list",
                    color = Color.White.copy(alpha = 0.4f),
                    modifier = Modifier.align(Alignment.Center)
                )
                else -> LazyColumn(
                    contentPadding = PaddingValues(vertical = 8.dp)
                ) {
                    items(daemons) { name ->
                        // function:DaemonCard — single daemon row card, long-press triggers sheet. calls: selected setter.
                        Surface(
                            modifier = Modifier
                                .fillMaxWidth()
                                .padding(horizontal = 12.dp, vertical = 4.dp)
                                .border(1.dp, Color.White.copy(alpha = 0.1f), RoundedCornerShape(12.dp))
                                .pointerInput(name) {
                                    detectTapGestures(onLongPress = { selected = name })
                                },
                            color = CardBg,
                            shape = RoundedCornerShape(12.dp)
                        ) {
                            Text(
                                text = name,
                                color = Color.White,
                                fontSize = 13.sp,
                                fontWeight = FontWeight.SemiBold,
                                modifier = Modifier.padding(horizontal = 16.dp, vertical = 14.dp)
                            )
                        }
                    }
                }
            }
        }
    }
}