// ProcessScreen.kt — Process manager UI. Lists all running processes (pid +
// SELinux label + name) from Process.getProcesses(). Search bar filters by name.
// Long-press opens a sheet: Signal (5 choices) or Root Access. Scrollbar
// appears on scroll, hides after 2s. All logic lives in Process.kt.
package device.admin.ui

import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.foundation.background
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.tween
import device.admin.Process
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

// function:ProcessScreen — root composable, owns state + scaffold. calls: ProcessRow, signal/root sheets.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun ProcessScreen(onBack: () -> Unit) {
    val scope       = rememberCoroutineScope()
    val snackbar    = remember { SnackbarHostState() }
    val listState   = rememberLazyListState()

    var procs       by remember { mutableStateOf<List<Map<String, String>>>(emptyList()) }
    var loading     by remember { mutableStateOf(true) }
    var searchText  by remember { mutableStateOf("") }

    var sheetProc   by remember { mutableStateOf<Map<String, String>?>(null) }
    var signalProc  by remember { mutableStateOf<Map<String, String>?>(null) }
    var rootLoading by remember { mutableStateOf(false) }
    var rootResult  by remember { mutableStateOf<Boolean?>(null) }
    var showRootDialog by remember { mutableStateOf(false) }

    // function:load — fetches process list on bg thread, updates state. calls: Process.getProcesses.
    fun load() {
        scope.launch {
            loading = true
            procs = withContext(Dispatchers.IO) { Process.getProcesses() }
            loading = false
        }
    }

    // function:sendSignal — sends signal on bg thread, shows snackbar, reloads. calls: Process.sendSignal.
    fun sendSignal(pid: Int, signal: String) {
        scope.launch {
            val ok = withContext(Dispatchers.IO) { Process.sendSignal(pid, signal) }
            snackbar.showSnackbar(if (ok) "Sent $signal to $pid" else "Failed to send $signal")
            if (ok) { delay(500); load() }
        }
    }

    // function:grantRoot — shows spinner dialog, calls Process.grantRoot, flips to result, auto-dismisses. calls: Process.grantRoot.
    fun grantRoot(pid: Int, domain: String) {
        showRootDialog = true
        rootLoading    = true
        rootResult     = null
        scope.launch {
            val ok = withContext(Dispatchers.IO) { Process.grantRoot(pid, domain) }
            rootLoading = false
            rootResult  = ok
            delay(800)
            showRootDialog = false
        }
    }

    LaunchedEffect(Unit) { load() }

    if (showRootDialog) RootDialog(rootLoading, rootResult)

    signalProc?.let { proc ->
        val sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true)
        val pid = proc["pid"]?.toIntOrNull() ?: 0
        ModalBottomSheet(
            onDismissRequest = { signalProc = null },
            sheetState       = sheetState,
            shape            = RoundedCornerShape(topStart = 20.dp, topEnd = 20.dp),
            dragHandle       = null,
            containerColor   = Color(0xFF1A1A1A)
        ) {
            HideBarsInDialog()
            Text(proc["name"] ?: "PID $pid", color = Color(0xFF00FFFF), fontWeight = FontWeight.Bold, fontSize = 14.sp,
                modifier = Modifier.padding(start = 20.dp, end = 20.dp, top = 20.dp, bottom = 12.dp))
            HorizontalDivider(color = Color.White.copy(alpha = 0.1f))
            listOf("SIGKILL","SIGTERM","SIGSTOP","SIGCONT","SIGHUP").forEach { sig ->
                val rowColor = if (sig == "SIGKILL") Color(0xFFFF5252) else Color.White
                TextButton(
                    onClick = { sendSignal(pid, sig); signalProc = null; sheetProc = null },
                    modifier = Modifier.fillMaxWidth().padding(horizontal = 8.dp)
                ) {
                    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                        Icon(if (sig == "SIGKILL") Icons.Default.Delete else Icons.Default.Edit, null,
                            tint = rowColor, modifier = Modifier.size(20.dp))
                        Spacer(Modifier.width(14.dp))
                        Text(sig, color = rowColor, fontWeight = FontWeight.Bold)
                    }
                }
            }
            Spacer(Modifier.height(8.dp))
        }
    }

    sheetProc?.let { proc ->
        val sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true)
        val pid = proc["pid"]?.toIntOrNull() ?: 0
        ModalBottomSheet(
            onDismissRequest = { sheetProc = null },
            sheetState       = sheetState,
            shape            = RoundedCornerShape(topStart = 20.dp, topEnd = 20.dp),
            dragHandle       = null,
            containerColor   = Color(0xFF1A1A1A)
        ) {
            HideBarsInDialog()
            Text(proc["name"] ?: "PID $pid", color = Color(0xFF00FFFF), fontWeight = FontWeight.Bold, fontSize = 14.sp,
                modifier = Modifier.padding(start = 20.dp, end = 20.dp, top = 20.dp, bottom = 12.dp))
            HorizontalDivider(color = Color.White.copy(alpha = 0.1f))
            listOf("Signal","Root Access").forEach { action ->
                TextButton(
                    onClick = {
                        when (action) {
                            "Signal"      -> signalProc = proc
                            "Root Access" -> { grantRoot(pid, proc["label"] ?: ""); sheetProc = null }
                        }
                    },
                    modifier = Modifier.fillMaxWidth().padding(horizontal = 8.dp)
                ) {
                    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                        Icon(if (action == "Signal") Icons.Default.Edit else Icons.Default.Lock, null,
                            tint = Color.White, modifier = Modifier.size(20.dp))
                        Spacer(Modifier.width(14.dp))
                        Text(action, color = Color.White, fontWeight = FontWeight.Bold)
                    }
                }
            }
            Spacer(Modifier.height(8.dp))
        }
    }

    Scaffold(
        containerColor = Color(0xFF0D0D0D),
        snackbarHost   = { SnackbarHost(snackbar) }
    ) { padding ->
        Column(Modifier.fillMaxSize().padding(padding)) {
            Row(
                Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 10.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                IconButton(onClick = onBack) {
                    Icon(Icons.Default.ArrowBack, null, tint = Color.White)
                }
                Text("Processes", color = Color.White, fontWeight = FontWeight.Bold,
                    fontSize = 18.sp, modifier = Modifier.weight(1f))
                IconButton(onClick = { load() }) {
                    Icon(Icons.Default.Refresh, null, tint = Color(0xFF00FFFF))
                }
            }
            OutlinedTextField(
                value = searchText,
                onValueChange = { searchText = it },
                placeholder = { Text("Search name / PID / user…", color = Color.White.copy(alpha = 0.38f)) },
                singleLine = true,
                modifier = Modifier.fillMaxWidth().padding(horizontal = 12.dp),
                colors = OutlinedTextFieldDefaults.colors(
                    focusedBorderColor   = Color(0xFF00FFFF),
                    unfocusedBorderColor = Color.White.copy(alpha = 0.24f),
                    focusedTextColor     = Color.White,
                    unfocusedTextColor   = Color.White
                )
            )
            Spacer(Modifier.height(8.dp))
            Box(Modifier.weight(1f)) {
                if (loading) {
                    CircularProgressIndicator(color = Color(0xFF00FFFF), modifier = Modifier.align(Alignment.Center))
                } else {
                    val filtered = procs.filter { p ->
                        searchText.isEmpty() ||
                        (p["name"]  ?: "").contains(searchText, ignoreCase = true) ||
                        (p["pid"]   ?: "").contains(searchText) ||
                        (p["user"]  ?: "").contains(searchText, ignoreCase = true)
                    }
                    LazyColumn(state = listState,
                        contentPadding = PaddingValues(horizontal = 12.dp, vertical = 4.dp),
                        verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        items(filtered, key = { it["pid"] ?: it.toString() }) { proc ->
                            ProcessRow(proc, onClick = { sheetProc = proc })
                        }
                    }
                    FastScrollbar(listState, filtered.size, scope)
                }
            }
        }
    }
}

// function:RootDialog — small dark card: spinner while granting, then check or cross. calls: HideBarsInDialog.
@Composable
private fun RootDialog(loading: Boolean, ok: Boolean?) {
    Dialog(onDismissRequest = {}) {
        Surface(color = Color(0xFF1A1A1A), shape = RoundedCornerShape(16.dp)) {
            Row(modifier = Modifier.padding(horizontal = 20.dp, vertical = 14.dp), verticalAlignment = Alignment.CenterVertically) {
                HideBarsInDialog()
                if (loading) {
                    CircularProgressIndicator(color = Color(0xFF00FFFF), strokeWidth = 2.dp, modifier = Modifier.size(20.dp))
                } else {
                    Icon(if (ok == true) Icons.Default.CheckCircle else Icons.Default.Cancel, null,
                        tint = if (ok == true) Color(0xFF69FF47) else Color(0xFFFF5252), modifier = Modifier.size(22.dp))
                }
                Spacer(Modifier.width(12.dp))
                Text(if (loading) "Granting root…" else if (ok == true) "Root granted" else "Root failed",
                    color = Color.White, fontWeight = FontWeight.Bold)
            }
        }
    }
}

// function:FastScrollbar — BoxScope extension so .align works; thumb on the right; shows while scrolling/dragging, hides 2s after idle; drag jumps the list. calls: detectDragGestures, listState.scrollToItem.
@Composable
private fun BoxScope.FastScrollbar(listState: androidx.compose.foundation.lazy.LazyListState, itemCount: Int, scope: kotlinx.coroutines.CoroutineScope) {
    if (itemCount == 0) return
    var dragging by remember { mutableStateOf(false) }
    var visible by remember { mutableStateOf(false) }
    val trackHeightPx = remember { mutableStateOf(0f) }
    val thumbHeightDp = 48.dp

    LaunchedEffect(listState.isScrollInProgress, dragging) {
        if (listState.isScrollInProgress || dragging) {
            visible = true
        } else {
            delay(2000)
            visible = false
        }
    }

    val alpha by animateFloatAsState(if (visible) 1f else 0f, animationSpec = tween(200), label = "scrollbarAlpha")
    val fraction = if (itemCount <= 1) 0f else listState.firstVisibleItemIndex.toFloat() / (itemCount - 1).toFloat()

    Box(
        Modifier
            .fillMaxHeight()
            .width(28.dp)
            .align(Alignment.CenterEnd)
            .alpha(alpha)
            .pointerInput(itemCount) {
                detectDragGestures(
                    onDragStart = { dragging = true },
                    onDragEnd = { dragging = false },
                    onDragCancel = { dragging = false },
                    onDrag = { change, _ ->
                        change.consume()
                        val h = trackHeightPx.value
                        if (h > 0f) {
                            val f = (change.position.y / h).coerceIn(0f, 1f)
                            val target = (f * (itemCount - 1)).toInt().coerceIn(0, itemCount - 1)
                            scope.launch { listState.scrollToItem(target) }
                        }
                    }
                )
            }
            .onGloballyPositioned { trackHeightPx.value = it.size.height.toFloat() }
    ) {
        val density = androidx.compose.ui.platform.LocalDensity.current
        val thumbTravelPx = with(density) { (trackHeightPx.value - thumbHeightDp.toPx()).coerceAtLeast(0f) }
        Box(
            Modifier
                .align(Alignment.TopEnd)
                .offset { IntOffset(0, (fraction * thumbTravelPx).toInt()) }
                .padding(end = 4.dp)
                .width(4.dp)
                .height(thumbHeightDp)
                .background(Color(0xFF00FFFF), RoundedCornerShape(2.dp))
        )
    }
}

// function:ProcessRow — one process card: name + pid + user + label, long-press opens action sheet. calls: onClick.
@Composable
fun ProcessRow(proc: Map<String, String>, onClick: () -> Unit) {
    Surface(
        color  = Color(0xFF141414),
        shape  = RoundedCornerShape(10.dp),
        modifier = Modifier.fillMaxWidth()
            .pointerInput(proc["pid"]) { detectTapGestures(onLongPress = { onClick() }) }
    ) {
        Column(Modifier.padding(horizontal = 14.dp, vertical = 10.dp)) {
            Text(proc["name"] ?: "?", color = Color.White, fontWeight = FontWeight.Bold,
                fontSize = 14.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Text(
                "PID ${proc["pid"] ?: "?"}  ·  ${proc["user"] ?: "?"}  ·  ${proc["label"] ?: "?"}",
                color = Color.White.copy(alpha = 0.54f), fontSize = 11.sp,
                maxLines = 1, overflow = TextOverflow.Ellipsis
            )
        }
    }
}