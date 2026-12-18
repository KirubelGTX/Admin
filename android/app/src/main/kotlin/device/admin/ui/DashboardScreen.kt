// DashboardScreen.kt — main dashboard after unlock. 2-column staggered grid of
// colored square buttons flying up from the screen bottom, row by row, on load.
// Opens sub-screens by growing the tapped button's color box to full screen, then fading the page in; close fades out then shrinks back.
// Touch mid-animation reverses it; up to 2 boxes at once, newest on top. matches Flutter dashboard style.
package device.admin.ui

import androidx.compose.animation.core.*
import androidx.compose.foundation.gestures.detectTapGestures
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
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.positionInRoot
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.activity.compose.BackHandler
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.boundsInRoot
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.IntSize
import device.admin.Shell
import device.admin.ui.MapView.MapScreen
import device.admin.MapView.mapFilesReady
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import kotlin.system.exitProcess

data class DashItem(val label: String, val icon: ImageVector, val color: Color)

val mapItem = DashItem("Map", Icons.Rounded.Map, Color(0xFF9BFFC9))

val dashItems = listOf(
    DashItem("Activity",        Icons.Rounded.ListAlt,          Color(0xFF64FFDA)),
    DashItem("Terminal",        Icons.Rounded.Terminal,         Color(0xFFEA80FC)),
    DashItem("File Transfer",   Icons.Rounded.FolderZip,        Color(0xFFFFAB40)),
    DashItem("Apps",            Icons.Rounded.Apps,             Color(0xFFFF80AB)),
    DashItem("Process",         Icons.Rounded.AccountTree,      Color(0xFF80D8FF)),
    DashItem("Daemons",         Icons.Rounded.Dns,              Color(0xFF82B1FF)),
    DashItem("SOC",             Icons.Rounded.Memory,           Color(0xFFB388FF)),
    DashItem("Permissions",     Icons.Rounded.Security,         Color(0xFF00FFFF)),
    DashItem("Connections",     Icons.Rounded.SettingsEthernet, Color(0xFF69FF47)),
    DashItem("Volume",          Icons.Rounded.VolumeUp,         Color(0xFFFFD740)),
    DashItem("Topics",          Icons.Rounded.Checklist,        Color(0xFFCCFF90)),
    DashItem("Screenshot",      Icons.Rounded.Screenshot,       Color(0xFFEEFF41)),
    DashItem("Bandwidth Lock",  Icons.Rounded.WifiTethering,    Color(0xFFFFAB40)),
    DashItem("Soft Reboot",     Icons.Rounded.RestartAlt,       Color(0xFFFF5252)),
    DashItem("Enforcement",     Icons.Rounded.WifiTethering,    Color(0xFF69FF47)),
    DashItem("Hotspot Devices", Icons.Rounded.Router,           Color(0xFFA7FFEB)),
)

// function:screenForLabel — maps a dashboard button label to the screen key it opens. calls: nothing.
val screenForLabel = mapOf(
    "Map"            to "map",
    "Activity"       to "activity",
    "Terminal"       to "terminal",
    "File Transfer"  to "filemanager",
    "Apps"           to "apps",
    "Process"        to "process",
    "Daemons"        to "daemons",
    "SOC"            to "soc",
    "Permissions"    to "permissions",
    "Connections"    to "connections",
    "Volume"         to "volume",
    "Topics"         to "topics",
    "Screenshot"     to "screenshot",
    "Bandwidth Lock" to "bandwidthlock",
    "Enforcement"    to "enforcement",
    "Hotspot Devices" to "hotspotdevices",
)

// class:BoxSlot — one transition box: animation values, page key, phase (0 idle, 1 opening, 2 open, 3 closing), page-on flag, start rect, color, running job. calls: nothing.
class BoxSlot {
    val prog = Animatable(0f)
    val rad = Animatable(0f)
    val fade = Animatable(0f)
    var page by mutableStateOf<String?>(null)
    var phase by mutableIntStateOf(0)
    var on by mutableStateOf(false)
    var origin by mutableStateOf(Rect.Zero)
    var tint by mutableStateOf(Color.Black)
    var job: kotlinx.coroutines.Job? = null
}

// function:DashboardScreen — hosts dashboard + 2 box slots (grow/shrink, page fade, touch reverse, newest on top, depth push). calls: DashboardBody, SlotLayer, startSlot, openSlot, closeSlot.
@Composable
fun DashboardScreen(masterPassword: String) {
    val scope = rememberCoroutineScope()
    val density = androidx.compose.ui.platform.LocalDensity.current
    val slots = remember { listOf(BoxSlot(), BoxSlot()) }
    var top by remember { mutableIntStateOf(0) }
    var boxPos by remember { mutableStateOf(Offset.Zero) }
    var boxSize by remember { mutableStateOf(IntSize.Zero) }
    val radPx = with(density) { 14.dp.toPx() }

    // function:openSlot — stops slot where it is, grows box to full screen then fades page in, puts slot on top. calls: nothing.
    fun openSlot(i: Int) {
        val s = slots[i]
        s.job?.cancel()
        top = i
        s.phase = 1
        s.job = scope.launch {
            s.prog.animateTo(1f, tween(500))
            s.on = true
            s.fade.animateTo(1f, tween(100))
            s.phase = 2
        }
    }

    // function:startSlot — fills a free slot with page, start rect and color, resets values, then opens it. calls: openSlot.
    fun startSlot(i: Int, page: String, rect: Rect, color: Color) {
        val s = slots[i]
        s.page = page; s.origin = rect.translate(-boxPos); s.tint = color; s.on = false
        scope.launch { s.prog.snapTo(0f); s.rad.snapTo(radPx); s.fade.snapTo(0f); openSlot(i) }
    }

    // function:closeSlot — stops slot where it is, fades page out, shrinks box back to its button, frees slot. calls: nothing.
    fun closeSlot(i: Int) {
        val s = slots[i]
        s.job?.cancel()
        s.phase = 3
        s.job = scope.launch {
            if (s.fade.value > 0f) s.fade.animateTo(0f, tween(100))
            s.on = false
            s.prog.animateTo(0f, tween(500))
            s.page = null; s.phase = 0
        }
    }

    Box(Modifier.fillMaxSize().onGloballyPositioned { boxPos = it.positionInRoot(); boxSize = it.size }) {
        Box(Modifier.fillMaxSize().graphicsLayer { val s = 1f - 0.12f * slots[top].prog.value; scaleX = s; scaleY = s }) {
            DashboardBody(isPageOpen = { slots.any { it.page != null } }, onOpen = { page, rect, color ->
                val free = slots.indexOfFirst { it.page == null }
                if (free >= 0 && slots.none { it.phase == 1 || it.phase == 2 }) startSlot(free, page, rect, color)
            })
            Box(Modifier.fillMaxSize().drawBehind { drawRect(Color.Black.copy(alpha = 0.45f * slots[top].prog.value)) })
        }
        for (i in listOf(1 - top, top)) {
            key(i) { SlotLayer(slots[i], masterPassword, boxSize, onOpen = { openSlot(i) }, onClose = { closeSlot(i) }) }
        }
        BackHandler(enabled = slots.any { it.page != null }) {
            listOf(top, 1 - top).firstOrNull { slots[it].phase == 1 || slots[it].phase == 2 }?.let { closeSlot(it) }
        }
    }
}

// function:SlotLayer — draws one slot: page over solid color, or the moving color box, plus touch catchers. calls: PageHost.
@Composable
fun SlotLayer(s: BoxSlot, masterPassword: String, boxSize: IntSize, onOpen: () -> Unit, onClose: () -> Unit) {
    val density = androidx.compose.ui.platform.LocalDensity.current
    val page = s.page ?: return
    if (s.on) {
        Box(
            Modifier.fillMaxSize()
                .drawBehind { drawRect(s.tint) }
                .pointerInput(Unit) { awaitPointerEventScope { while (true) awaitPointerEvent() } }
        ) {
            Box(Modifier.fillMaxSize().graphicsLayer { alpha = s.fade.value }) {
                PageHost(page, masterPassword, onBack = onClose)
            }
        }
    } else {
        val p = s.prog.value
        val w = s.origin.width + (boxSize.width - s.origin.width) * p
        val h = s.origin.height + (boxSize.height - s.origin.height) * p
        Box(
            Modifier
                .offset { IntOffset((s.origin.left * (1f - p)).toInt(), (s.origin.top * (1f - p)).toInt()) }
                .size(with(density) { w.toDp() }, with(density) { h.toDp() })
                .clip(RoundedCornerShape(with(density) { s.rad.value.toDp() }))
                .drawBehind { drawRect(s.tint) }
                .then(if (s.phase == 3) Modifier.pointerInput(Unit) { detectTapGestures(onPress = { onOpen() }) } else Modifier)
        )
    }
    if (s.phase == 1 || (s.phase == 3 && s.on)) {
        Box(Modifier.fillMaxSize().pointerInput(s.phase) { detectTapGestures(onPress = { if (s.phase == 1) onClose() else onOpen() }) })
    }
}

// function:PageHost — shows the sub-screen for a key. calls: every sub-screen composable.
@Composable
fun PageHost(key: String, masterPassword: String, onBack: () -> Unit) {
    when (key) {
        "map"           -> MapScreen()
        "activity"      -> ActivityScreen(masterPassword = masterPassword, onBack = onBack)
        "terminal"      -> TerminalScreen(onBack = onBack)
        "connections"   -> ConnectionsScreen(onBack = onBack)
        "daemons"       -> DaemonsScreen(onBack = onBack)
        "filemanager"   -> FileManagerScreen(onBack = onBack)
        "process"       -> ProcessScreen(onBack = onBack)
        "soc"           -> SOCScreen(onBack = onBack)
        "screenshot"    -> ScreenShotScreen(onBack = onBack)
        "bandwidthlock" -> BDLockScreen(onBack = onBack)
        "apps"          -> APKManagerScreen(onBack = onBack)
        "topics"        -> TopicsScreen(onBack = onBack)
        "volume"        -> VolumeControlScreen(onBack = onBack)
        "permissions"   -> PermissionsScreen(onBack = onBack)
        "enforcement"   -> EnforcementScreen(onBack = onBack)
        "hotspotdevices" -> HotspotDevicesScreen(onBack = onBack)
    }
}

// function:DashboardBody — 2-column dashboard with stagger anim + appbar. calls: AnimatedDashButton, LifecycleEventObserver.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun DashboardBody(isPageOpen: () -> Boolean, onOpen: (String, Rect, Color) -> Unit) {
    
    var showId by remember { mutableIntStateOf(0) }
    var seenId by remember { mutableIntStateOf(-1) }
    var wasAway by remember { mutableStateOf(false) }
    var mapCheckId by remember { mutableIntStateOf(0) }
    val lifeOwner = androidx.compose.ui.platform.LocalLifecycleOwner.current
    DisposableEffect(lifeOwner) {
        val obs = LifecycleEventObserver { _, event ->
            if (event == Lifecycle.Event.ON_STOP) wasAway = true
            if (event == Lifecycle.Event.ON_RESUME) mapCheckId++
            if (event == Lifecycle.Event.ON_RESUME && wasAway) {
                wasAway = false
                if (!isPageOpen()) showId++
            }
        }
        lifeOwner.lifecycle.addObserver(obs)
        onDispose { lifeOwner.lifecycle.removeObserver(obs) }
    }


    var mapReady by remember { mutableStateOf(false) }
    LaunchedEffect(mapCheckId) { mapReady = withContext(Dispatchers.IO) { mapFilesReady() } }
    val scrollState = rememberScrollState()
    var showRebootDialog by remember { mutableStateOf(false) }
    var rebooting by remember { mutableStateOf(false) }

    if (rebooting) {
        AlertDialog(
            onDismissRequest = {},
            containerColor = CardBg,
            title = { Text("Rebooting...", color = Color.White) },
            text = { CircularProgressIndicator(color = CyanAccent) },
            confirmButton = {}
        )
    }

    if (showRebootDialog) {
        AlertDialog(
            onDismissRequest = { showRebootDialog = false },
            containerColor = CardBg,
            title = { Text("Soft Reboot?", color = Color.White) },
            text = { Text("Kills zygote + system_server. Android restarts userspace. Continue?", color = Color(0xFFAAAAAA)) },
            confirmButton = {
                TextButton(onClick = {
                    showRebootDialog = false
                    rebooting = true
                    Shell.cmd("killall -9 zygote64").submit { rebooting = false }
                }) { Text("Yes", color = Color(0xFFFF5252), fontWeight = FontWeight.Bold) }
            },
            dismissButton = {
                TextButton(onClick = { showRebootDialog = false }) { Text("No") }
            }
        )
    }

    Scaffold(
        containerColor = DarkBg,
        topBar = {
            TopAppBar(
                title = { Text("Device Admin", fontWeight = FontWeight.Bold) },
                colors = TopAppBarDefaults.topAppBarColors(
                    containerColor = DarkBg,
                    titleContentColor = Color.White
                ),
                actions = {
                    IconButton(onClick = { exitProcess(0) }) {
                        Icon(Icons.Rounded.PowerSettingsNew, contentDescription = "Exit", tint = Color(0xFFFF5252))
                    }
                }
            )
        }
    ) { padding ->
        Column(
            modifier = Modifier
                .padding(padding)
                .fillMaxSize()
                .verticalScroll(scrollState)
                .padding(24.dp),
            horizontalAlignment = Alignment.CenterHorizontally
        ) {
            Spacer(Modifier.height(20.dp))
            Icon(Icons.Rounded.Shield, contentDescription = null, tint = CyanAccent, modifier = Modifier.size(72.dp))
            Spacer(Modifier.height(32.dp))

            val leftItems  = (if (mapReady) dashItems + mapItem else dashItems).filterIndexed { i, _ -> i % 2 == 0 }
            val rightItems = (if (mapReady) dashItems + mapItem else dashItems).filterIndexed { i, _ -> i % 2 != 0 }

            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.Top
            ) {
                // left column
                Column(modifier = Modifier.weight(1f)) {
                    leftItems.forEachIndexed { i, item ->
                        AnimatedDashButton(index = i * 2, showId = showId, seenId = seenId, item = item, onTap = { rect ->
                            if (item.label == "Soft Reboot") showRebootDialog = true
                            else screenForLabel[item.label]?.let { seenId = showId; onOpen(it, rect, item.color) }
                        })
                        Spacer(Modifier.height(16.dp))
                    }
                }

                Spacer(Modifier.width(16.dp))

                // right column — offset down 60dp like Flutter
                Column(modifier = Modifier.weight(1f).padding(top = 60.dp)) {
                    rightItems.forEachIndexed { i, item ->
                        AnimatedDashButton(index = i * 2 + 1, showId = showId, seenId = seenId, item = item, onTap = { rect ->
                            if (item.label == "Soft Reboot") showRebootDialog = true
                            else screenForLabel[item.label]?.let { seenId = showId; onOpen(it, rect, item.color) }
                        })
                        Spacer(Modifier.height(16.dp))
                    }
                }
            }
        }
    }
}

// function:AnimatedDashButton — flies DashButton up from screen bottom at constant speed, row by row, only on first start + app refocus. calls: DashButton.
@Composable
fun AnimatedDashButton(index: Int, showId: Int, seenId: Int, item: DashItem, onTap: (Rect) -> Unit) {
    val startId = remember { showId }
    val playFirst = remember { showId != seenId }
    val flyPx = remember { Animatable(if (playFirst) 10000f else 0f) }
    val restY = remember { mutableFloatStateOf(-1f) }
    val restRect = remember { mutableStateOf(Rect.Zero) }
    val screenPx = androidx.compose.ui.platform.LocalConfiguration.current.screenHeightDp * androidx.compose.ui.platform.LocalDensity.current.density
    LaunchedEffect(restY.floatValue >= 0f, showId) {
        if (restY.floatValue < 0f) return@LaunchedEffect
        if (showId == startId && !playFirst) return@LaunchedEffect
        flyPx.snapTo(10000f)
        kotlinx.coroutines.delay((index / 2) * 80L)
        val distance = screenPx
        flyPx.snapTo(distance)
        flyPx.animateTo(0f, tween((distance / 6.4f).toInt().coerceAtLeast(1), easing = LinearEasing))
    }
    Box(modifier = Modifier.onGloballyPositioned { if (restY.floatValue < 0f) restY.floatValue = 0f; restRect.value = it.boundsInRoot() }) {
        Box(modifier = Modifier.graphicsLayer { translationY = flyPx.value }) {
            DashButton(item = item, onTap = { onTap(restRect.value) })
        }
    }
}

// function:DashButton — square colored button with icon + label. calls: nothing.
@Composable
fun DashButton(item: DashItem, onTap: () -> Unit) {
    AspectRatio1Button(color = item.color, onTap = onTap) {
        Column(
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.Center,
            modifier = Modifier.fillMaxSize().padding(8.dp)
        ) {
            Icon(item.icon, contentDescription = null, modifier = Modifier.size(32.dp), tint = Color.Black)
            Spacer(Modifier.height(8.dp))
            Text(
                text = item.label,
                color = Color.Black,
                fontWeight = FontWeight.Bold,
                fontSize = 14.sp,
                textAlign = TextAlign.Center,
                maxLines = 2,
                overflow = TextOverflow.Ellipsis
            )
        }
    }
}

// function:AspectRatio1Button — 1:1 aspect ratio elevated button container. calls: nothing.
@Composable
fun AspectRatio1Button(color: Color, onTap: () -> Unit, content: @Composable BoxScope.() -> Unit) {
    Box(modifier = Modifier.aspectRatio(1f)) {
        Button(
            onClick = onTap,
            modifier = Modifier.fillMaxSize(),
            shape = RoundedCornerShape(14.dp),
            colors = ButtonDefaults.buttonColors(containerColor = color),
            contentPadding = PaddingValues(0.dp)
        ) {
            Box(modifier = Modifier.fillMaxSize(), content = content)
        }
    }
}