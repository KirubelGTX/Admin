// FileManagerScreen.kt — split-screen file manager. Left=Phone, Right=PC.
// Phone listings via FileManagerBridge.request(). PC listings via DaemonSocket
// sendMessage FL:FRA, reply caught from LogStore. Transfers: SN/SNC use
// FileTransferManager. RC sends FL:RCA then FILE_D. RCC uses FileTransferManager.
// Progress + done signals caught live from LogStore listener.
package device.admin.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import device.admin.DaemonSocket
import device.admin.FileManagerBridge
import device.admin.FileTransferManager
import device.admin.LogStore
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull
import kotlin.coroutines.resume

// data:FsEntry — one file/folder entry name and type.
data class FsEntry(val name: String, val isFolder: Boolean)

// function:parseEntries — parses [name.folder,name.file,...] listing string into FsEntry list sorted folders-first a-z. calls: nothing.
private fun parseEntries(line: String): List<FsEntry> {
    val start = line.indexOf('[')
    val end   = line.lastIndexOf(']')
    if (start == -1 || end == -1 || end <= start) return emptyList()
    val raw = line.substring(start + 1, end)
    if (raw.isBlank()) return emptyList()
    return raw.split(',').map { e ->
        val isFolder = e.endsWith(".folder") || e.endsWith(".sym_folder")
        val name = e
            .replace(".sym_folder", "").replace(".sym_file", "")
            .replace(".folder",     "").replace(".file",    "").trim()
        FsEntry(name, isFolder)
    }.sortedWith(compareByDescending<FsEntry> { it.isFolder }.thenBy { it.name })
}

// function:bridgeRequest — wraps FileManagerBridge callback into a suspend fun. calls: FileManagerBridge.request.
private suspend fun bridgeRequest(path: String): String =
    suspendCancellableCoroutine { cont ->
        FileManagerBridge.request(path) { result -> cont.resume(result) }
    }

// function:FileManagerScreen — root composable, owns all state + scaffold. calls: FileSidePanel, ActionBar.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun FileManagerScreen(onBack: () -> Unit) {
    val scope        = rememberCoroutineScope()
    val snackbar     = remember { SnackbarHostState() }

    var phonePath      by remember { mutableStateOf("/") }
    var phoneEntries   by remember { mutableStateOf<List<FsEntry>>(emptyList()) }
    var phoneLoading   by remember { mutableStateOf(false) }
    val phoneSelected  = remember { mutableStateOf(mutableSetOf<String>()) }.value

    var pcPath         by remember { mutableStateOf("/") }
    var pcEntries      by remember { mutableStateOf<List<FsEntry>>(emptyList()) }
    var pcLoading      by remember { mutableStateOf(false) }
    val pcSelected     = remember { mutableStateOf(mutableSetOf<String>()) }.value

    var transferring   by remember { mutableStateOf(false) }
    var transferStatus by remember { mutableStateOf("") }

    // function:loadPhone — fetches phone listing via FileManagerBridge, updates state. calls: bridgeRequest.
    fun loadPhone(path: String) {
        scope.launch {
            phoneLoading = true
            phoneEntries = emptyList()
            phoneSelected.clear()
            val raw = withContext(Dispatchers.IO) { bridgeRequest(path) }
            phoneEntries = parseEntries(raw)
            phoneLoading = false
        }
    }

    // function:loadPc — sends FL:FRA to PC, waits for FL:FAA reply via LogStore, updates state. calls: DaemonSocket.sendMessage, LogStore.
    fun loadPc(path: String) {
        scope.launch {
            pcLoading = true
            pcEntries = emptyList()
            pcSelected.clear()
            withContext(Dispatchers.IO) {
                DaemonSocket.sendMessage("FL:FRA|AA:LA|[$path]")
            }
            val line = withTimeoutOrNull(5000) {
                suspendCancellableCoroutine { cont ->
                    var listener: ((String) -> Unit)? = null
                    listener = { l ->
                        if (l.contains("FL:FAA") && !cont.isCompleted) {
                            LogStore.removeListener(listener!!)
                            cont.resume(l)
                        }
                    }
                    LogStore.addListener(listener)
                    cont.invokeOnCancellation { LogStore.removeListener(listener!!) }
                }
            } ?: ""
            pcEntries = parseEntries(line)
            pcLoading = false
        }
    }

    // function:doRC — sends FL:RCA, waits for accepted reply, then sends FILE_D. calls: DaemonSocket.
    fun doRC() {
        val pcSrc   = "$pcPath/${pcSelected.first()}"
        val phoneDst = if (phonePath == "/") "/${pcSelected.first()}" else "$phonePath/${pcSelected.first()}"
        transferring = true
        transferStatus = "📡 Sending RC..."
        scope.launch {
            withContext(Dispatchers.IO) {
                DaemonSocket.sendMessage("FL:RCA|AA:LA|[$pcSrc]:[$phoneDst]")
            }
            val accepted = withTimeoutOrNull(5000) {
                suspendCancellableCoroutine { cont ->
                    var listener: ((String) -> Unit)? = null
                    listener = { l ->
                        if (l.contains("FL:RCA") && l.contains("accepted") && !cont.isCompleted) {
                            LogStore.removeListener(listener!!)
                            cont.resume(true)
                        }
                    }
                    LogStore.addListener(listener)
                    cont.invokeOnCancellation { LogStore.removeListener(listener!!) }
                }
            } ?: false
            if (!accepted) {
                transferring = false
                transferStatus = "❌ PC rejected transfer"
                return@launch
            }
            withContext(Dispatchers.IO) { DaemonSocket.sendCommand("FILE_D") }
        }
    }

    // LogStore listener — catches PROGRESS, FILETRANSUC, wired once on launch.
    DisposableEffect(Unit) {
        val listener: (String) -> Unit = { line ->
            when {
                line.contains("PROGRESS:") -> {
                    val part = line.split("PROGRESS:").getOrElse(1) { "" }.trim()
                    transferStatus = "📦 $part"
                }
                line.contains("FILETRANSUC") -> {
                    transferStatus = "✅ Done!"
                    transferring   = false
                    loadPhone(phonePath)
                    loadPc(pcPath)
                }
            }
        }
        LogStore.addListener(listener)
        onDispose { LogStore.removeListener(listener) }
    }

    LaunchedEffect(Unit) { loadPhone("/"); loadPc("/") }

    Scaffold(
        containerColor = DarkBg,
        snackbarHost   = { SnackbarHost(snackbar) },
        topBar = {
            TopAppBar(
                title = { Text("File Manager", fontWeight = FontWeight.Bold) },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.Default.ArrowBack, contentDescription = "Back", tint = Color.White)
                    }
                },
                colors = TopAppBarDefaults.topAppBarColors(
                    containerColor    = DarkBg,
                    titleContentColor = Color.White
                )
            )
        }
    ) { padding ->
        Column(Modifier.fillMaxSize().padding(padding)) {

            // split panels
            Row(Modifier.weight(1f)) {
                // function:PhonePanel — phone side file panel. calls: FileSidePanel.
                FileSidePanel(
                    modifier   = Modifier.weight(1f),
                    label      = "📱 Phone",
                    color      = CyanAccent,
                    path       = phonePath,
                    entries    = phoneEntries,
                    loading    = phoneLoading,
                    selected   = phoneSelected,
                    onFolder   = { name ->
                        val next = if (phonePath == "/") "/$name" else "$phonePath/$name"
                        phonePath = next; loadPhone(next)
                    },
                    onUp       = {
                        if (phonePath != "/") {
                            val up = phonePath.substringBeforeLast('/').ifEmpty { "/" }
                            phonePath = up; loadPhone(up)
                        }
                    },
                    onSelect   = { name ->
                        if (phoneSelected.contains(name)) phoneSelected.remove(name)
                        else phoneSelected.add(name)
                    }
                )
                Box(Modifier.width(1.dp).fillMaxHeight().background(Color(0xFF2A2A2A)))
                // function:PcPanel — PC side file panel. calls: FileSidePanel.
                FileSidePanel(
                    modifier   = Modifier.weight(1f),
                    label      = "💻 PC",
                    color      = Color(0xFFCE93D8),
                    path       = pcPath,
                    entries    = pcEntries,
                    loading    = pcLoading,
                    selected   = pcSelected,
                    onFolder   = { name ->
                        val next = if (pcPath == "/") "/$name" else "$pcPath/$name"
                        pcPath = next; loadPc(next)
                    },
                    onUp       = {
                        if (pcPath != "/") {
                            val up = pcPath.substringBeforeLast('/').ifEmpty { "/" }
                            pcPath = up; loadPc(up)
                        }
                    },
                    onSelect   = { name ->
                        if (pcSelected.contains(name)) pcSelected.remove(name)
                        else pcSelected.add(name)
                    }
                )
            }

            // status bar
            if (transferStatus.isNotEmpty()) {
                Box(
                    Modifier.fillMaxWidth()
                        .background(Color(0xFF1A1A1A))
                        .padding(horizontal = 16.dp, vertical = 8.dp)
                ) {
                    Text(transferStatus, color = Color.White.copy(alpha = 0.7f), fontSize = 13.sp)
                }
            }

            // action bar
            Row(
                Modifier
                    .fillMaxWidth()
                    .background(Color(0xFF141414))
                    .padding(horizontal = 12.dp, vertical = 10.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                val oneSNFile = phoneSelected.size == 1 &&
                    phoneEntries.none { it.name == phoneSelected.first() && it.isFolder }

                // function:FmActionBtn — small outlined transfer button. calls: onTap.
                FmActionBtn("SN",  CyanAccent,          oneSNFile && !transferring)         { FileTransferManager.startSnaSend(
                    "$phonePath/${phoneSelected.first()}",
                    if (pcPath == "/") "/${phoneSelected.first()}" else "$pcPath/${phoneSelected.first()}"
                ) }
                Spacer(Modifier.width(8.dp))
                FmActionBtn("SNC", Color(0xFF64FFDA),   phoneSelected.isNotEmpty() && !transferring) {
                    FileTransferManager.startSncaSend(
                        phoneSelected.map { "$phonePath/$it" }, pcPath
                    )
                    transferring = true; transferStatus = "📡 Sending SNC..."
                }
                Spacer(Modifier.width(8.dp))
                val onePCFile = pcSelected.size == 1 &&
                    pcEntries.none { it.name == pcSelected.first() && it.isFolder }
                FmActionBtn("RC",  Color(0xFFCE93D8),   onePCFile && !transferring)         { doRC() }
                Spacer(Modifier.width(8.dp))
                FmActionBtn("RCC", Color(0xFFB39DDB),   pcSelected.isNotEmpty() && !transferring) {
                    FileTransferManager.startRccaSend(
                        pcSelected.map { "$pcPath/$it" },
                        if (phonePath == "/") "/compact.zip" else "$phonePath/compact.zip"
                    )
                    transferring = true; transferStatus = "📡 Sending RCC..."
                }
                Spacer(Modifier.weight(1f))
                if (transferring) CircularProgressIndicator(
                    color = Color(0xFFFFAB40),
                    strokeWidth = 2.dp,
                    modifier = Modifier.size(20.dp)
                )
            }
        }
    }
}

// function:FileSidePanel — one file browser panel (phone or PC). calls: nothing.
@Composable
fun FileSidePanel(
    modifier:  Modifier,
    label:     String,
    color:     Color,
    path:      String,
    entries:   List<FsEntry>,
    loading:   Boolean,
    selected:  Set<String>,
    onFolder:  (String) -> Unit,
    onUp:      () -> Unit,
    onSelect:  (String) -> Unit,
) {
    Column(modifier) {
        // header
        Row(
            Modifier.fillMaxWidth().background(Color(0xFF1A1A1A))
                .padding(horizontal = 10.dp, vertical = 8.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(label, color = color, fontWeight = FontWeight.Bold, fontSize = 13.sp)
            Spacer(Modifier.weight(1f))
            IconButton(onClick = onUp, modifier = Modifier.size(24.dp)) {
                Icon(Icons.Default.ArrowUpward, contentDescription = "Up", tint = color, modifier = Modifier.size(16.dp))
            }
        }
        // path bar
        Box(
            Modifier.fillMaxWidth().background(Color(0xFF111111))
                .padding(horizontal = 10.dp, vertical = 4.dp)
        ) {
            Text(path, color = Color.White.copy(alpha = 0.38f), fontSize = 11.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
        // list
        Box(Modifier.weight(1f)) {
            when {
                loading -> CircularProgressIndicator(
                    color = color, strokeWidth = 2.dp,
                    modifier = Modifier.size(24.dp).align(Alignment.Center)
                )
                entries.isEmpty() -> Text(
                    "Empty", color = Color.White.copy(alpha = 0.24f),
                    fontSize = 12.sp, modifier = Modifier.align(Alignment.Center)
                )
                else -> LazyColumn {
                    items(entries) { e ->
                        val sel = selected.contains(e.name)
                        Box(
                            Modifier.fillMaxWidth()
                                .background(if (sel) color.copy(alpha = 0.15f) else Color.Transparent)
                                .pointerInput(e.name) {
                                    detectTapGestures(
                                        onTap       = { if (e.isFolder) onFolder(e.name) else onSelect(e.name) },
                                        onLongPress = { onSelect(e.name) }
                                    )
                                }
                                .padding(horizontal = 10.dp, vertical = 7.dp)
                        ) {
                            Row(verticalAlignment = Alignment.CenterVertically) {
                                Icon(
                                    if (e.isFolder) Icons.Default.Folder else Icons.Default.InsertDriveFile,
                                    contentDescription = null,
                                    tint = if (e.isFolder) color else Color.White.copy(alpha = 0.38f),
                                    modifier = Modifier.size(16.dp)
                                )
                                Spacer(Modifier.width(8.dp))
                                Text(
                                    e.name,
                                    color = if (sel) color else Color.White.copy(alpha = 0.7f),
                                    fontSize = 12.sp, maxLines = 1, overflow = TextOverflow.Ellipsis,
                                    modifier = Modifier.weight(1f)
                                )
                                if (sel) Icon(Icons.Default.CheckCircle, contentDescription = null, tint = color, modifier = Modifier.size(14.dp))
                            }
                        }
                    }
                }
            }
        }
    }
}

// function:FmActionBtn — small outlined labeled button for transfer actions. calls: onTap.
@Composable
fun FmActionBtn(label: String, color: Color, enabled: Boolean, onTap: () -> Unit) {
    OutlinedButton(
        onClick = onTap,
        enabled = enabled,
        shape = RoundedCornerShape(10.dp),
        colors = ButtonDefaults.outlinedButtonColors(
            contentColor         = color,
            disabledContentColor = Color.White.copy(alpha = 0.24f)
        ),
        border = BorderStroke(1.dp, if (enabled) color.copy(alpha = 0.6f) else Color.White.copy(alpha = 0.12f)),
        contentPadding = PaddingValues(horizontal = 16.dp, vertical = 10.dp)
    ) {
        Text(label, fontWeight = FontWeight.Bold, fontSize = 13.sp)
    }
}