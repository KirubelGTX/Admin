// APKManagerScreen.kt — root screen of the Apps manager: top bar, Normal/System tabs, app list.
// Loads installed apps + running processes; imprisoned list opens from the top-bar icon.
// Rows and sheets live in their own files in this folder.
// All logic calls the APKManager files directly — no MethodChannel.

package device.admin.ui

import android.content.Context
import android.media.AudioManager
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.layout.*
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import device.admin.Scanner
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

// function:APKManagerScreen — root composable, scaffold + 2 tabs + imprisoned icon. calls: AppList, loadApps, ImprisonedScreen.
@OptIn(ExperimentalMaterial3Api::class, ExperimentalFoundationApi::class)
@Composable
fun APKManagerScreen(onBack: () -> Unit) {
    val ctx = LocalContext.current
    val scope = rememberCoroutineScope()

    var normalApps by remember { mutableStateOf<List<Scanner.AppEntry>>(emptyList()) }
    var systemApps by remember { mutableStateOf<List<Scanner.AppEntry>>(emptyList()) }
    var loading by remember { mutableStateOf(true) }
    var selectedTab by remember { mutableStateOf(0) }
    var showImprisoned by remember { mutableStateOf(false) }
    var maxVolume by remember { mutableStateOf(15) }
    var snackMsg by remember { mutableStateOf<String?>(null) }
    val snackState = remember { SnackbarHostState() }

    // loadApps — fetches installed apps + running processes, splits normal/system
    fun loadApps() {
        scope.launch(Dispatchers.IO) {
            val running = Scanner.getRunningProcesses(ctx)
            val all = Scanner.getInstalledApps(ctx).map { entry ->
                val matched = running.firstOrNull { it.name.startsWith(entry.packageName) }
                entry.copy(running = matched != null, pid = matched?.pid)
            }
            withContext(Dispatchers.Main) {
                normalApps = all.filter { !it.isSystem }
                systemApps = all.filter { it.isSystem }
                loading = false
            }
        }
    }

    LaunchedEffect(Unit) {
        val am = ctx.getSystemService(Context.AUDIO_SERVICE) as AudioManager
        maxVolume = am.getStreamMaxVolume(AudioManager.STREAM_MUSIC)
        loadApps()
    }

    LaunchedEffect(snackMsg) {
        snackMsg?.let { snackState.showSnackbar(it); snackMsg = null }
    }

    if (showImprisoned) {
        ImprisonedScreen(
            ctx = ctx,
            onBack = { showImprisoned = false; loadApps() },
            onSnack = { snackMsg = it }
        )
        return
    }

    Scaffold(
        containerColor = DarkBg,
        snackbarHost = { SnackbarHost(snackState) },
        topBar = {
            TopAppBar(
                title = { Text("Apps & Processes", color = Color.White, fontWeight = FontWeight.Bold) },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.Rounded.ArrowBack, contentDescription = null, tint = CyanAccent)
                    }
                },
                actions = {
                    IconButton(onClick = { showImprisoned = true }) {
                        Icon(Icons.Rounded.LockClock, contentDescription = "Imprisoned", tint = CyanAccent)
                    }
                },
                colors = TopAppBarDefaults.topAppBarColors(containerColor = DarkBg)
            )
        }
    ) { padding ->
        Column(modifier = Modifier.padding(padding).fillMaxSize()) {
            TabRow(
                selectedTabIndex = selectedTab,
                containerColor = CardBg,
                contentColor = CyanAccent
            ) {
                Tab(selected = selectedTab == 0, onClick = { selectedTab = 0 },
                    text = { Text("Normal", color = if (selectedTab == 0) CyanAccent else Color.Gray) })
                Tab(selected = selectedTab == 1, onClick = { selectedTab = 1 },
                    text = { Text("System", color = if (selectedTab == 1) CyanAccent else Color.Gray) })
            }
            if (loading) {
                Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
                    CircularProgressIndicator(color = CyanAccent)
                }
            } else {
                val list = if (selectedTab == 0) normalApps else systemApps
                AppList(
                    apps = list,
                    ctx = ctx,
                    maxVolume = maxVolume,
                    onSnack = { snackMsg = it },
                    onReload = { loadApps() }
                )
            }
        }
    }
}