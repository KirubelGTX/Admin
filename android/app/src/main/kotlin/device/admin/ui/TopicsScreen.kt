// TopicsScreen.kt — two-mode page: Tools (Topics + Stuffs) and Rem (Reminders).
// Tools: reads/writes /data/admin/Configurations/Main/topics.xml directly via File.
// Rem: calls Reminders.kt callbacks for getAll/add/update/authFinish/authErase/authOnly.
// Swipe rem = authFinish. Tap rem = description popup. Long-press rem = actions sheet. Stuffs swipe = hide for visit.
// Topics: draggable reorder in move mode, long-press = actions sheet.
package device.admin.ui

import androidx.compose.animation.*
import androidx.compose.foundation.*
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.detectDragGesturesAfterLongPress
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.*
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.*
import androidx.compose.foundation.layout.Row
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import device.admin.GeoLine
import device.admin.LocationRem
import device.admin.LocationRemEntry
import device.admin.LocationTracker
import device.admin.ui.MapView.LineDrawScreen
import device.admin.ui.MapView.LocationNameDialog
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlinx.coroutines.withContext
import java.io.File
import android.view.View
import android.view.Window
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogWindowProvider
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import kotlin.coroutines.resume
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.layout.onSizeChanged

// ── XML helpers ──────────────────────────────────────────────────────────────

// function:escapeXml — escapes &<>" so names never break XML structure. calls: nothing.
private fun escapeXml(s: String) = s
    .replace("&", "&amp;").replace("<", "&lt;")
    .replace(">", "&gt;").replace("\"", "&quot;")

// function:unescapeXml — reverses escapeXml when reading back. calls: nothing.
private fun unescapeXml(s: String) = s
    .replace("&quot;", "\"").replace("&gt;", ">")
    .replace("&lt;", "<").replace("&amp;", "&")

// function:shortTime — "HH:MM:SS:MS:AM|PM" → "HH:MM AM|PM" for display. calls: nothing.
private fun shortTime(h: String): String {
    val p = h.split(":")
    if (p.size < 3) return h
    val ampm = if (p.size >= 5) p[4] else if (p.size == 3) p[2] else ""
    return if (ampm.isEmpty()) "${p[0]}:${p[1]}" else "${p[0]}:${p[1]} $ampm"
}

// function:toFullHuman — "HH:MM" + ampm → "HH:MM:00:000:AM|PM". calls: nothing.
private fun toFullHuman(raw: String, ampm: String): String {
    val parts = raw.trim().replace(" ", ":").split(":")
    var hour = parts.getOrNull(0)?.toIntOrNull() ?: 12
    if (hour < 1) hour = 1; if (hour > 12) hour = ((hour - 1) % 12) + 1
    val min  = parts.getOrNull(1)?.toIntOrNull()?.coerceIn(0, 59) ?: 0
    return "${hour.toString().padStart(2,'0')}:${min.toString().padStart(2,'0')}:00:000:$ampm"
}

// function:toMinute — "HH:MM:SS:MS:AM|PM" → minutes since midnight, null on bad input. calls: nothing.
private fun toMinute(h: String): Int? {
    val p = h.split(":"); if (p.size != 5) return null
    val hh = p[0].toIntOrNull() ?: return null
    val mm = p[1].toIntOrNull() ?: return null
    val ap = p[4].uppercase()
    if (hh !in 1..12 || mm !in 0..59 || (ap != "AM" && ap != "PM")) return null
    val h24 = when { ap == "PM" && hh != 12 -> hh + 12; ap == "AM" && hh == 12 -> 0; else -> hh }
    return h24 * 60 + mm
}

// ── data classes ─────────────────────────────────────────────────────────────

data class Topic(val name: String, val stuffs: MutableList<String> = mutableListOf())
data class ReminderUi(
    val name: String, val desc: String,
    val sTime: String, val eTime: String,
    val date: String, val checked: String,
    val multiple: Boolean = false,
    val group: String = "",
    val count: Int = 0
)

// ── dialog request types ──────────────────────────────────────────────────────

data class ConfirmReq(val title: String, val msg: String, val cb: (Boolean) -> Unit)
data class NameReq(val title: String, val hint: String, val existing: List<String>, val cb: (String?) -> Unit)
data class ActionReq(val label: String, val actions: List<String>, val cb: (String?) -> Unit)
data class AddRemReq(val existing: List<String>, val cb: (String, String, List<Triple<String, String, String>>) -> Unit)
data class EditRemReq(val rem: ReminderUi, val existing: List<String>, val cb: (String, String, String, String, String, String) -> Unit)
data class EditGroupReq(val group: String, val desc: String, val slots: List<Triple<String, String, String>>, val existing: List<String>, val cb: (String, String, List<Triple<String, String, String>>) -> Unit)

// class:MultiSlot — one time+day block inside a "multiple" reminder's add dialog. calls: nothing.
class MultiSlot {
    var sRaw by mutableStateOf("")
    var sAmPm by mutableStateOf("AM")
    var eRaw by mutableStateOf("")
    var eAmPm by mutableStateOf("AM")
    var days by mutableStateOf(setOf<String>())
}

// ── dialog scope ──────────────────────────────────────────────────────────────

// function:TopicsScreenScope — holds the 5 dialog state slots so suspend helpers can write to them. calls: nothing.
class TopicsScreenScope {
    var confirmReq  by mutableStateOf<ConfirmReq?>(null)
    var nameReq     by mutableStateOf<NameReq?>(null)
    var actionReq   by mutableStateOf<ActionReq?>(null)
    var addRemReq   by mutableStateOf<AddRemReq?>(null)
    var editRemReq  by mutableStateOf<EditRemReq?>(null)
    var editGroupReq by mutableStateOf<EditGroupReq?>(null)
}

// ── disk helpers ─────────────────────────────────────────────────────────────

private const val TOPICS_PATH = "/data/admin/Configurations/Main/topics.xml"

// function:loadTopics — reads topics.xml, parses topic+stuff entries, returns list. calls: File.
private fun loadTopics(): List<Topic> {
    val f = File(TOPICS_PATH); if (!f.exists()) return emptyList()
    val raw = try { f.readText() } catch (_: Exception) { return emptyList() }
    return Regex("""<topic name="(.*?)">(.*?)</topic>""", RegexOption.DOT_MATCHES_ALL)
        .findAll(raw).map { m ->
            val name   = unescapeXml(m.groupValues[1])
            val stuffs = Regex("""<stuff>(.*?)</stuff>""", RegexOption.DOT_MATCHES_ALL)
                .findAll(m.groupValues[2]).map { unescapeXml(it.groupValues[1]) }.toMutableList()
            Topic(name, stuffs)
        }.toList()
}

// function:saveTopics — serializes topic list to topics.xml. calls: File.
private fun saveTopics(topics: List<Topic>) {
    val sb = StringBuilder("<topics>\n")
    topics.forEach { t ->
        sb.append("  <topic name=\"${escapeXml(t.name)}\">\n")
        t.stuffs.forEach { s -> sb.append("    <stuff>${escapeXml(s)}</stuff>\n") }
        sb.append("  </topic>\n")
    }
    sb.append("</topics>\n")
    val f = File(TOPICS_PATH); f.parentFile?.mkdirs(); f.writeText(sb.toString())
}

// ── auth dialog helper ────────────────────────────────────────────────────────

// function:AuthDialog — spinner/check/cancel dialog that updates live from a state string, hides bars. calls: HideBarsInDialog.
@Composable
private fun AuthDialog(status: String) {
    Dialog(onDismissRequest = {}) {
        Surface(color = Color(0xFF1A1A1A), shape = RoundedCornerShape(16.dp)) {
            Row(modifier = Modifier.padding(horizontal = 20.dp, vertical = 14.dp), verticalAlignment = Alignment.CenterVertically) {
                HideBarsInDialog()
                if (status == "Authenticating" || status == "saving") {
                    CircularProgressIndicator(color = CyanAccent, strokeWidth = 2.dp, modifier = Modifier.size(20.dp))
                } else {
                    val ok = status.startsWith("✅") || status == "Authenticated" || status == "saved"
                    Icon(
                        if (ok) Icons.Default.CheckCircle else Icons.Default.Cancel,
                        null, tint = if (ok) GreenAcc else RedAcc,
                        modifier = Modifier.size(22.dp)
                    )
                }
                Spacer(Modifier.width(12.dp))
                Text(status, color = Color.White, fontWeight = FontWeight.Bold)
            }
        }
    }
}

// ── AM/PM toggle ─────────────────────────────────────────────────────────────

// function:AmPmToggle — cyan/dark segmented AM|PM selector. calls: onSelect.
@Composable
private fun AmPmToggle(value: String, onSelect: (String) -> Unit) {
    Row {
        listOf("AM", "PM").forEachIndexed { i, v ->
            val active = value == v
            val shape  = if (i == 0) RoundedCornerShape(topStart = 8.dp, bottomStart = 8.dp)
                         else        RoundedCornerShape(topEnd   = 8.dp, bottomEnd   = 8.dp)
            Box(
                Modifier.background(if (active) CyanAccent else Color(0xFF2A2A2A), shape)
                    .clickable { onSelect(v) }
                    .padding(horizontal = 10.dp, vertical = 8.dp)
            ) {
                Text(v, color = if (active) Color.Black else Color.White.copy(alpha = 0.54f),
                    fontWeight = FontWeight.Bold, fontSize = 12.sp)
            }
        }
    }
}

// ── day chips ────────────────────────────────────────────────────────────────

// function:DayChips — zig-zag 2-row brick chips (MON WED FRI SUN / TUE THU SAT), selected = cyan. calls: onToggle.
@Composable
private fun DayChips(selected: Set<String>, onToggle: (String) -> Unit) {
    val rows = listOf(listOf("MON","WED","FRI","SUN"), listOf("TUE","THU","SAT"))
    Column(Modifier.fillMaxWidth(), horizontalAlignment = Alignment.CenterHorizontally) {
    Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
    rows.forEachIndexed { r, rowDays ->
    Row(Modifier.padding(start = if (r == 1) 22.dp else 0.dp), horizontalArrangement = Arrangement.spacedBy(22.dp)) {
        rowDays.forEach { d ->
            val sel = selected.contains(d)
            Box(
                Modifier.width(44.dp).background(if (sel) CyanAccent else Color(0xFF2A2A2A), RoundedCornerShape(8.dp))
                    .clickable { onToggle(d) }
                    .padding(vertical = 6.dp),
                contentAlignment = Alignment.Center
            ) {
                Text(d, color = if (sel) Color.Black else Color.White.copy(alpha = 0.54f),
                    fontSize = 11.sp, fontWeight = FontWeight.Bold)
            }
        }
    }
    }
    }
    }
}

// ── main screen ──────────────────────────────────────────────────────────────

// function:TopicsScreen — root composable, owns mode + all state + scaffold. calls: ToolsTab, RemTab, HideBarsInDialog.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun TopicsScreen(onBack: () -> Unit) {
    val scope    = rememberCoroutineScope()
    val snackbar = remember { SnackbarHostState() }

    var mode         by remember { mutableStateOf("tools") }
    var loading      by remember { mutableStateOf(true) }
    var reloading    by remember { mutableStateOf(false) }
    var moveMode     by remember { mutableStateOf(false) }
    var currentTopic by remember { mutableStateOf(-1) }
    var descRem by remember { mutableStateOf<ReminderUi?>(null) }
    var showLineDraw by remember { mutableStateOf(false) }
    var pendingLines by remember { mutableStateOf<List<GeoLine>?>(null) }

    var topics    by remember { mutableStateOf<List<Topic>>(emptyList()) }
    var reminders by remember { mutableStateOf<List<ReminderUi>>(emptyList()) }
    var locRems by remember { mutableStateOf<List<LocationRemEntry>>(emptyList()) }

    var authStatus  by remember { mutableStateOf("") }
    var showAuthDlg by remember { mutableStateOf(false) }

    val dlg = remember { TopicsScreenScope() }

    // function:load — reads topics from disk + reminders from Reminders.getAll on bg. calls: loadTopics, Reminders.getAll.
    fun load() {
        scope.launch {
            val t = withContext(Dispatchers.IO) { loadTopics() }
            val r = withContext(Dispatchers.IO) {
                device.admin.Reminders.getAll().map { m ->
                    ReminderUi(
                        m["name"]?:"", m["desc"]?:"", m["sTime"]?:"", m["eTime"]?:"", m["date"]?:"", m["checked"]?:"false",
                        multiple = m["multiple"] == "true", group = m["group"] ?: "", count = m["count"]?.toIntOrNull() ?: 0
                    )
                }
            }
            topics    = t
            reminders = r
            loading   = false
            locRems   = withContext(Dispatchers.IO) { LocationRem.getAll() }
        }
    }

    // function:reloadRem — calls Reminders.reload on bg, shows snackbar. calls: Reminders.reload.
    fun reloadRem() {
        if (reloading) return
        reloading = true
        scope.launch {
            val fresh = withContext(Dispatchers.IO) {
                device.admin.Reminders.reload().map { m ->
                    ReminderUi(
                        m["name"]?:"", m["desc"]?:"", m["sTime"]?:"", m["eTime"]?:"", m["date"]?:"", m["checked"]?:"false",
                        multiple = m["multiple"] == "true", group = m["group"] ?: "", count = m["count"]?.toIntOrNull() ?: 0
                    )
                }
            }
            reminders = fresh
            reloading = false
            locRems = withContext(Dispatchers.IO) { LocationRem.getAll() }
            snackbar.showSnackbar("Reloaded ${fresh.size} reminder(s)")
        }
    }

    // function:saveTops — persists current topics list on bg. calls: saveTopics.
    fun saveTops() { scope.launch { withContext(Dispatchers.IO) { saveTopics(topics) } } }

    // function:authCall — shows auth dialog, runs a Reminders callback op, dismisses after result. calls: showAuthDlg.
    suspend fun authCall(initial: String, op: suspend (onResult: (String) -> Unit) -> Unit): String =
        suspendCancellableCoroutine { cont ->
            authStatus  = initial
            showAuthDlg = true
            scope.launch {
                op { result ->
                    authStatus = when (result) {
                        "success"     -> "✅ Done"
                        "failed"      -> "❌ Failed"
                        "uimd_dead"   -> "❌ UIMD dead"
                        "not_found"   -> "❌ Not found"
                        "no_security" -> "⚠️ No security set"
                        else          -> result
                    }
                    scope.launch {
                        kotlinx.coroutines.delay(800)
                        showAuthDlg = false
                        if (!cont.isCompleted) cont.resume(result)
                    }
                }
            }
        }

    LaunchedEffect(Unit) { load() }

    if (showAuthDlg) AuthDialog(authStatus)


    descRem?.let { r ->
        Dialog(onDismissRequest = { descRem = null }) {
            Surface(
                color = Color(0xFF1A1A1A), shape = RoundedCornerShape(20.dp),
                modifier = Modifier.clickable { descRem = null }
            ) {
                Column(Modifier.padding(20.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    HideBarsInDialog()
                    Text(r.name, color = CyanAccent, fontWeight = FontWeight.Bold, fontSize = 16.sp)
                    Text(if (r.desc.isBlank()) "No description" else r.desc, color = Color.White)
                }
            }
        }
    }

    dlg.confirmReq?.let { req ->
        AlertDialog(
            onDismissRequest = { req.cb(false); dlg.confirmReq = null },
            containerColor   = Color(0xFF1A1A1A),
            title = { Text(req.title, color = Color.White, fontWeight = FontWeight.Bold) },
            text  = {
                HideBarsInDialog()
                Text(req.msg,   color = Color.White.copy(alpha = 0.7f))
            },
            confirmButton = {
                TextButton(onClick = { req.cb(true);  dlg.confirmReq = null }) {
                    Text("OK", color = CyanAccent, fontWeight = FontWeight.Bold) }
            },
            dismissButton = {
                TextButton(onClick = { req.cb(false); dlg.confirmReq = null }) {
                    Text("Cancel", color = Color.White.copy(alpha = 0.54f)) }
            }
        )
    }

    dlg.nameReq?.let { req ->
        var nameVal by remember(req) { mutableStateOf("") }
        var nameErr by remember(req) { mutableStateOf("") }
        AlertDialog(
            onDismissRequest = { req.cb(null); dlg.nameReq = null },
            containerColor   = Color(0xFF1A1A1A),
            title = { Text(req.title, color = Color.White, fontWeight = FontWeight.Bold) },
            text  = {
                Column {
                    OutlinedTextField(
                        value = nameVal, onValueChange = { nameVal = it; nameErr = "" },
                        placeholder = { Text(req.hint, color = Color.White.copy(alpha = 0.38f)) },
                        singleLine  = true,
                        colors = OutlinedTextFieldDefaults.colors(
                            focusedBorderColor   = CyanAccent,
                            unfocusedBorderColor = Color.White.copy(alpha = 0.24f),
                            focusedTextColor     = Color.White,
                            unfocusedTextColor   = Color.White
                        )
                    )
                    HideBarsInDialog()
                    if (nameErr.isNotEmpty())
                        Text(nameErr, color = RedAcc, fontSize = 12.sp)
                }
            },
            confirmButton = {
                TextButton(onClick = {
                    val v = nameVal.trim()
                    when {
                        v.isEmpty()              -> nameErr = "Name can't be empty"
                        req.existing.contains(v) -> nameErr = "Name already exists"
                        else -> { req.cb(v); dlg.nameReq = null }
                    }
                }) { Text("OK", color = CyanAccent, fontWeight = FontWeight.Bold) }
            },
            dismissButton = {
                TextButton(onClick = { req.cb(null); dlg.nameReq = null }) {
                    Text("Cancel", color = Color.White.copy(alpha = 0.54f)) }
            }
        )
    }

    dlg.actionReq?.let { req ->
        val sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true)
        ModalBottomSheet(
            onDismissRequest = { req.cb(null); dlg.actionReq = null },
            sheetState       = sheetState,
            shape            = RoundedCornerShape(topStart = 20.dp, topEnd = 20.dp),
            dragHandle       = null,
            containerColor   = Color(0xFF1A1A1A)
        ) {
            HideBarsInDialog()
            Text(req.label, color = CyanAccent, fontWeight = FontWeight.Bold, fontSize = 14.sp,
                modifier = Modifier.padding(start = 20.dp, end = 20.dp, top = 20.dp, bottom = 12.dp))
            HorizontalDivider(color = Color.White.copy(alpha = 0.1f))
            req.actions.forEach { action ->
                TextButton(
                    onClick = { req.cb(action); dlg.actionReq = null },
                    modifier = Modifier.fillMaxWidth().padding(horizontal = 8.dp)
                ) {
                    val rowColor = if (action == "Erase") RedAcc else Color.White
                    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                        Icon(if (action == "Erase") Icons.Default.Delete else Icons.Default.Edit, null, tint = rowColor, modifier = Modifier.size(20.dp))
                        Spacer(Modifier.width(14.dp))
                        Text(action, color = rowColor, fontWeight = FontWeight.Bold)
                    }
                }
            }
            Spacer(Modifier.height(8.dp))
        }
    }

    dlg.addRemReq?.let { req ->
        var rName  by remember(req) { mutableStateOf("") }
        var rDesc  by remember(req) { mutableStateOf("") }
        var sRaw   by remember(req) { mutableStateOf("") }
        var sAmPm  by remember(req) { mutableStateOf("AM") }
        var eRaw   by remember(req) { mutableStateOf("") }
        var eAmPm  by remember(req) { mutableStateOf("AM") }
        var days   by remember(req) { mutableStateOf(setOf<String>()) }
        var err    by remember(req) { mutableStateOf("") }
        var isMultiple by remember(req) { mutableStateOf(false) }
        var countRaw   by remember(req) { mutableStateOf("") }
        val multiSlots = remember(req) { mutableStateListOf<MultiSlot>() }
        Dialog(onDismissRequest = { dlg.addRemReq = null }) {
        Surface(color = Color(0xFF1A1A1A), shape = RoundedCornerShape(20.dp)) {
            Column(Modifier.verticalScroll(rememberScrollState()).padding(20.dp),
                verticalArrangement = Arrangement.spacedBy(12.dp)) {
                HideBarsInDialog()
                Text("New Reminder", color = CyanAccent, fontWeight = FontWeight.Bold, fontSize = 16.sp)
                val nameHasUnderscore = rName.contains("_")
                OutlinedTextField(value = rName, onValueChange = { rName = it; err = "" },
                    label = { Text("Name", color = Color.White.copy(alpha = 0.54f)) }, singleLine = true,
                    isError = nameHasUnderscore,
                    shape = RoundedCornerShape(8.dp), colors = OutlinedTextFieldDefaults.colors(
                        focusedBorderColor = if (nameHasUnderscore) RedAcc else CyanAccent,
                        unfocusedBorderColor = if (nameHasUnderscore) RedAcc else Color.White.copy(alpha = 0.24f),
                        errorBorderColor = RedAcc, errorTextColor = Color.White, errorLabelColor = RedAcc, errorCursorColor = RedAcc,
                        focusedTextColor = Color.White, unfocusedTextColor = Color.White),
                    modifier = Modifier.fillMaxWidth())
                if (nameHasUnderscore) Text("No underscores allowed", color = RedAcc, fontSize = 12.sp)
                OutlinedTextField(value = rDesc, onValueChange = { rDesc = it },
                    label = { Text("Desc", color = Color.White.copy(alpha = 0.54f)) }, singleLine = true,
                    shape = RoundedCornerShape(8.dp), colors = OutlinedTextFieldDefaults.colors(focusedBorderColor = CyanAccent,
                        unfocusedBorderColor = Color.White.copy(alpha = 0.24f),
                        focusedTextColor = Color.White, unfocusedTextColor = Color.White),
                    modifier = Modifier.fillMaxWidth())
                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                    Text("Multiple", color = Color.White.copy(alpha = 0.54f), fontSize = 13.sp)
                    Spacer(Modifier.weight(1f))
                    Switch(checked = isMultiple, onCheckedChange = { v ->
                        isMultiple = v
                        if (!v) { countRaw = ""; multiSlots.clear() }
                        err = ""
                    }, colors = SwitchDefaults.colors(checkedThumbColor = CyanAccent, checkedTrackColor = CyanAccent.copy(alpha = 0.4f)))
                }
                if (isMultiple) {
                    OutlinedTextField(value = countRaw, onValueChange = { v ->
                        countRaw = v.filter { it.isDigit() }
                        err = ""
                        val n = countRaw.toIntOrNull()
                        if (n == null || n <= 0) { multiSlots.clear() }
                        else {
                            val capped = n.coerceAtMost(10)
                            while (multiSlots.size < capped) multiSlots.add(MultiSlot())
                            while (multiSlots.size > capped) multiSlots.removeAt(multiSlots.size - 1)
                        }
                    }, label = { Text("Enter count", color = Color.White.copy(alpha = 0.54f)) }, singleLine = true,
                        shape = RoundedCornerShape(8.dp), colors = OutlinedTextFieldDefaults.colors(focusedBorderColor = CyanAccent,
                            unfocusedBorderColor = Color.White.copy(alpha = 0.24f),
                            focusedTextColor = Color.White, unfocusedTextColor = Color.White),
                        modifier = Modifier.fillMaxWidth())
                    val dupEntries = mutableListOf<Triple<Int, String, String>>()
                    multiSlots.forEachIndexed { i, s ->
                        if (s.sRaw.isNotBlank()) dupEntries.add(Triple(i, "s", toFullHuman(s.sRaw, s.sAmPm)))
                        if (s.eRaw.isNotBlank()) dupEntries.add(Triple(i, "e", toFullHuman(s.eRaw, s.eAmPm)))
                    }
                    val dupKeySet = dupEntries.groupBy { it.third }.filterValues { it.size > 1 }.keys
                    fun isSlotDup(i: Int, field: String): Boolean {
                        val slot = multiSlots[i]
                        val raw = if (field == "s") slot.sRaw else slot.eRaw
                        if (raw.isBlank()) return false
                        val k = if (field == "s") toFullHuman(slot.sRaw, slot.sAmPm) else toFullHuman(slot.eRaw, slot.eAmPm)
                        return dupKeySet.contains(k)
                    }
                    multiSlots.forEachIndexed { i, slot ->
                        Text("#${i + 1}", color = CyanAccent, fontWeight = FontWeight.Bold, fontSize = 12.sp)
                        val sDup = isSlotDup(i, "s")
                        val eDup = isSlotDup(i, "e")
                        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            OutlinedTextField(value = slot.sRaw, onValueChange = { slot.sRaw = it; err = "" },
                                label = { Text("Start HH:MM", color = Color.White.copy(alpha = 0.54f)) }, singleLine = true,
                                isError = sDup,
                                shape = RoundedCornerShape(8.dp), colors = OutlinedTextFieldDefaults.colors(
                                    focusedBorderColor = if (sDup) RedAcc else CyanAccent,
                                    unfocusedBorderColor = if (sDup) RedAcc else Color.White.copy(alpha = 0.24f),
                                    errorBorderColor = RedAcc, errorTextColor = Color.White, errorLabelColor = RedAcc, errorCursorColor = RedAcc,
                                    focusedTextColor = Color.White, unfocusedTextColor = Color.White),
                                modifier = Modifier.weight(1f))
                            AmPmToggle(slot.sAmPm) { slot.sAmPm = it }
                        }
                        if (sDup) Text("same time as another box", color = RedAcc, fontSize = 11.sp)
                        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            OutlinedTextField(value = slot.eRaw, onValueChange = { slot.eRaw = it; err = "" },
                                label = { Text("End HH:MM", color = Color.White.copy(alpha = 0.54f)) }, singleLine = true,
                                isError = eDup,
                                shape = RoundedCornerShape(8.dp), colors = OutlinedTextFieldDefaults.colors(
                                    focusedBorderColor = if (eDup) RedAcc else CyanAccent,
                                    unfocusedBorderColor = if (eDup) RedAcc else Color.White.copy(alpha = 0.24f),
                                    errorBorderColor = RedAcc, errorTextColor = Color.White, errorLabelColor = RedAcc, errorCursorColor = RedAcc,
                                    focusedTextColor = Color.White, unfocusedTextColor = Color.White),
                                modifier = Modifier.weight(1f))
                            AmPmToggle(slot.eAmPm) { slot.eAmPm = it }
                        }
                        if (eDup) Text("same time as another box", color = RedAcc, fontSize = 11.sp)
                        Text("Days", color = Color.White.copy(alpha = 0.54f), fontSize = 12.sp)
                        DayChips(slot.days) { d -> slot.days = if (slot.days.contains(d)) slot.days - d else slot.days + d }
                    }
                } else {
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        OutlinedTextField(value = sRaw, onValueChange = { sRaw = it; err = "" },
                            label = { Text("Start HH:MM", color = Color.White.copy(alpha = 0.54f)) }, singleLine = true,
                            shape = RoundedCornerShape(8.dp), colors = OutlinedTextFieldDefaults.colors(focusedBorderColor = CyanAccent,
                                unfocusedBorderColor = Color.White.copy(alpha = 0.24f),
                                focusedTextColor = Color.White, unfocusedTextColor = Color.White),
                            modifier = Modifier.weight(1f))
                        AmPmToggle(sAmPm) { sAmPm = it }
                    }
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        OutlinedTextField(value = eRaw, onValueChange = { eRaw = it; err = "" },
                            label = { Text("End HH:MM", color = Color.White.copy(alpha = 0.54f)) }, singleLine = true,
                            shape = RoundedCornerShape(8.dp), colors = OutlinedTextFieldDefaults.colors(focusedBorderColor = CyanAccent,
                                unfocusedBorderColor = Color.White.copy(alpha = 0.24f),
                                focusedTextColor = Color.White, unfocusedTextColor = Color.White),
                            modifier = Modifier.weight(1f))
                        AmPmToggle(eAmPm) { eAmPm = it }
                    }
                    Text("Days", color = Color.White.copy(alpha = 0.54f), fontSize = 12.sp)
                    DayChips(days) { d -> days = if (days.contains(d)) days - d else days + d }
                }
                if (err.isNotEmpty()) Text(err, color = RedAcc, fontSize = 12.sp)
                fun buildTimes(): List<Triple<String, String, String>>? {
                    if (isMultiple) {
                        val built = mutableListOf<Triple<String, String, String>>()
                        for ((i, slot) in multiSlots.withIndex()) {
                            val sT = toFullHuman(slot.sRaw, slot.sAmPm)
                            val eT = toFullHuman(slot.eRaw, slot.eAmPm)
                            built.add(Triple(sT, eT, slot.days.joinToString(",")))
                        }
                        return built
                    } else {
                        val sT = toFullHuman(sRaw, sAmPm)
                        val eT = toFullHuman(eRaw, eAmPm)
                        return listOf(Triple(sT, eT, days.joinToString(",")))
                    }
                }
                val canSave = run {
                    val n = rName.trim()
                    if (n.isEmpty() || n.contains("_") || req.existing.contains(n)) return@run false
                    if (!isMultiple) {
                        if (days.isEmpty()) return@run false
                        val sT = toFullHuman(sRaw, sAmPm); val eT = toFullHuman(eRaw, eAmPm)
                        val sM = toMinute(sT); val eM = toMinute(eT)
                        if (sM == null || eM == null || sM >= eM) return@run false
                    } else {
                        if (multiSlots.isEmpty()) return@run false
                        val allTimes = mutableListOf<String>()
                        for (slot in multiSlots) {
                            if (slot.days.isEmpty()) return@run false
                            val sT = toFullHuman(slot.sRaw, slot.sAmPm); val eT = toFullHuman(slot.eRaw, slot.eAmPm)
                            val sM = toMinute(sT); val eM = toMinute(eT)
                            if (sM == null || eM == null || sM >= eM) return@run false
                            allTimes.add(sT); allTimes.add(eT)
                        }
                        if (allTimes.size != allTimes.distinct().size) return@run false
                    }
                    true
                }
                Button(
                    onClick = {
                        val n = rName.trim()
                        val times = buildTimes()
                        if (times != null) { req.cb(n, rDesc.trim(), times); dlg.addRemReq = null }
                    },
                    enabled = canSave,
                    colors = ButtonDefaults.buttonColors(containerColor = CyanAccent, disabledContainerColor = Color.White.copy(alpha = 0.12f)),
                    modifier = Modifier.fillMaxWidth()
                ) { Text("Save", color = if (canSave) Color.Black else Color.White.copy(alpha = 0.38f), fontWeight = FontWeight.Bold) }
            }
            }
        }
    }

    dlg.editRemReq?.let { req ->
        val sParts = req.rem.sTime.split(":")
        val eParts = req.rem.eTime.split(":")
        var rName  by remember(req) { mutableStateOf(req.rem.name) }
        var rDesc  by remember(req) { mutableStateOf(req.rem.desc) }
        var sRaw   by remember(req) { mutableStateOf("${sParts.getOrElse(0){""}}:${sParts.getOrElse(1){""}}" ) }
        var sAmPm  by remember(req) { mutableStateOf(sParts.getOrElse(4){"AM"}) }
        var eRaw   by remember(req) { mutableStateOf("${eParts.getOrElse(0){""}}:${eParts.getOrElse(1){""}}" ) }
        var eAmPm  by remember(req) { mutableStateOf(eParts.getOrElse(4){"AM"}) }
        var days   by remember(req) { mutableStateOf(req.rem.date.split(",").filter { it.isNotEmpty() }.toSet()) }
        var err    by remember(req) { mutableStateOf("") }
        Dialog(onDismissRequest = { dlg.editRemReq = null }) {
        Surface(color = Color(0xFF1A1A1A), shape = RoundedCornerShape(20.dp)) {
            Column(Modifier.verticalScroll(rememberScrollState()).padding(20.dp),
                verticalArrangement = Arrangement.spacedBy(12.dp)) {
                HideBarsInDialog()
                Text("Edit Reminder", color = CyanAccent, fontWeight = FontWeight.Bold, fontSize = 16.sp)
                val nameHasUnderscore = rName.contains("_")
                OutlinedTextField(value = rName, onValueChange = { rName = it; err = "" },
                    label = { Text("Name", color = Color.White.copy(alpha = 0.54f)) }, singleLine = true,
                    isError = nameHasUnderscore,
                    shape = RoundedCornerShape(8.dp), colors = OutlinedTextFieldDefaults.colors(
                        focusedBorderColor = if (nameHasUnderscore) RedAcc else CyanAccent,
                        unfocusedBorderColor = if (nameHasUnderscore) RedAcc else Color.White.copy(alpha = 0.24f),
                        errorBorderColor = RedAcc, errorTextColor = Color.White, errorLabelColor = RedAcc, errorCursorColor = RedAcc,
                        focusedTextColor = Color.White, unfocusedTextColor = Color.White),
                    modifier = Modifier.fillMaxWidth())
                if (nameHasUnderscore) Text("No underscores allowed", color = RedAcc, fontSize = 12.sp)
                OutlinedTextField(value = rDesc, onValueChange = { rDesc = it },
                    label = { Text("Desc", color = Color.White.copy(alpha = 0.54f)) }, singleLine = true,
                    shape = RoundedCornerShape(8.dp), colors = OutlinedTextFieldDefaults.colors(focusedBorderColor = CyanAccent,
                        unfocusedBorderColor = Color.White.copy(alpha = 0.24f),
                        focusedTextColor = Color.White, unfocusedTextColor = Color.White),
                    modifier = Modifier.fillMaxWidth())
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    OutlinedTextField(value = sRaw, onValueChange = { sRaw = it; err = "" },
                        label = { Text("Start HH:MM", color = Color.White.copy(alpha = 0.54f)) }, singleLine = true,
                        shape = RoundedCornerShape(8.dp), colors = OutlinedTextFieldDefaults.colors(focusedBorderColor = CyanAccent,
                            unfocusedBorderColor = Color.White.copy(alpha = 0.24f),
                            focusedTextColor = Color.White, unfocusedTextColor = Color.White),
                        modifier = Modifier.weight(1f))
                    AmPmToggle(sAmPm) { sAmPm = it }
                }
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    OutlinedTextField(value = eRaw, onValueChange = { eRaw = it; err = "" },
                        label = { Text("End HH:MM", color = Color.White.copy(alpha = 0.54f)) }, singleLine = true,
                        shape = RoundedCornerShape(8.dp), colors = OutlinedTextFieldDefaults.colors(focusedBorderColor = CyanAccent,
                            unfocusedBorderColor = Color.White.copy(alpha = 0.24f),
                            focusedTextColor = Color.White, unfocusedTextColor = Color.White),
                        modifier = Modifier.weight(1f))
                    AmPmToggle(eAmPm) { eAmPm = it }
                }
                Text("Days", color = Color.White.copy(alpha = 0.54f), fontSize = 12.sp)
                DayChips(days) { d -> days = if (days.contains(d)) days - d else days + d }
                if (err.isNotEmpty()) Text(err, color = RedAcc, fontSize = 12.sp)
                val editCanSave = run {
                    val n = rName.trim()
                    if (n.isEmpty() || n.contains("_")) return@run false
                    if (n != req.rem.name && req.existing.contains(n)) return@run false
                    if (days.isEmpty()) return@run false
                    val sT = toFullHuman(sRaw, sAmPm); val eT = toFullHuman(eRaw, eAmPm)
                    val sM = toMinute(sT); val eM = toMinute(eT)
                    sM != null && eM != null && sM < eM
                }
                Button(
                    onClick = {
                        val n = rName.trim()
                        val sT = toFullHuman(sRaw, sAmPm)
                        val eT = toFullHuman(eRaw, eAmPm)
                        val dateStr = days.joinToString(",")
                        req.cb(req.rem.name, n, rDesc.trim(), sT, eT, dateStr); dlg.editRemReq = null
                    },
                    enabled = editCanSave,
                    colors = ButtonDefaults.buttonColors(containerColor = CyanAccent, disabledContainerColor = Color.White.copy(alpha = 0.12f)),
                    modifier = Modifier.fillMaxWidth()
                ) { Text("Save", color = if (editCanSave) Color.Black else Color.White.copy(alpha = 0.38f), fontWeight = FontWeight.Bold) }
            }
            }
        }
    }

    dlg.editGroupReq?.let { req ->
        var rName  by remember(req) { mutableStateOf(req.group) }
        var rDesc  by remember(req) { mutableStateOf(req.desc) }
        var countRaw by remember(req) { mutableStateOf(req.slots.size.toString()) }
        val multiSlots = remember(req) {
            mutableStateListOf<MultiSlot>().apply {
                req.slots.forEach { (sT, eT, d) ->
                    val sp = sT.split(":"); val ep = eT.split(":")
                    add(MultiSlot().apply {
                        sRaw  = "${sp.getOrElse(0){""}}:${sp.getOrElse(1){""}}"
                        sAmPm = sp.getOrElse(4){"AM"}
                        eRaw  = "${ep.getOrElse(0){""}}:${ep.getOrElse(1){""}}"
                        eAmPm = ep.getOrElse(4){"AM"}
                        days  = d.split(",").filter { it.isNotEmpty() }.toSet()
                    })
                }
            }
        }
        var err by remember(req) { mutableStateOf("") }
        Dialog(onDismissRequest = { dlg.editGroupReq = null }) {
        Surface(color = Color(0xFF1A1A1A), shape = RoundedCornerShape(20.dp)) {
            Column(Modifier.verticalScroll(rememberScrollState()).padding(20.dp),
                verticalArrangement = Arrangement.spacedBy(12.dp)) {
                HideBarsInDialog()
                Text("Edit Multiple Reminder", color = CyanAccent, fontWeight = FontWeight.Bold, fontSize = 16.sp)
                val nameHasUnderscore = rName.contains("_")
                OutlinedTextField(value = rName, onValueChange = { rName = it; err = "" },
                    label = { Text("Name", color = Color.White.copy(alpha = 0.54f)) }, singleLine = true,
                    isError = nameHasUnderscore,
                    shape = RoundedCornerShape(8.dp), colors = OutlinedTextFieldDefaults.colors(
                        focusedBorderColor = if (nameHasUnderscore) RedAcc else CyanAccent,
                        unfocusedBorderColor = if (nameHasUnderscore) RedAcc else Color.White.copy(alpha = 0.24f),
                        errorBorderColor = RedAcc, errorTextColor = Color.White, errorLabelColor = RedAcc, errorCursorColor = RedAcc,
                        focusedTextColor = Color.White, unfocusedTextColor = Color.White),
                    modifier = Modifier.fillMaxWidth())
                if (nameHasUnderscore) Text("No underscores allowed", color = RedAcc, fontSize = 12.sp)
                OutlinedTextField(value = rDesc, onValueChange = { rDesc = it },
                    label = { Text("Desc", color = Color.White.copy(alpha = 0.54f)) }, singleLine = true,
                    shape = RoundedCornerShape(8.dp), colors = OutlinedTextFieldDefaults.colors(focusedBorderColor = CyanAccent,
                        unfocusedBorderColor = Color.White.copy(alpha = 0.24f),
                        focusedTextColor = Color.White, unfocusedTextColor = Color.White),
                    modifier = Modifier.fillMaxWidth())
                OutlinedTextField(value = countRaw, onValueChange = { v ->
                    countRaw = v.filter { it.isDigit() }
                    err = ""
                    val n = countRaw.toIntOrNull()
                    if (n == null || n <= 0) { multiSlots.clear() }
                    else {
                        val capped = n.coerceAtMost(10)
                        while (multiSlots.size < capped) multiSlots.add(MultiSlot())
                        while (multiSlots.size > capped) multiSlots.removeAt(multiSlots.size - 1)
                    }
                }, label = { Text("Enter count", color = Color.White.copy(alpha = 0.54f)) }, singleLine = true,
                    shape = RoundedCornerShape(8.dp), colors = OutlinedTextFieldDefaults.colors(focusedBorderColor = CyanAccent,
                        unfocusedBorderColor = Color.White.copy(alpha = 0.24f),
                        focusedTextColor = Color.White, unfocusedTextColor = Color.White),
                    modifier = Modifier.fillMaxWidth())
                val dupEntries = mutableListOf<Triple<Int, String, String>>()
                multiSlots.forEachIndexed { i, s ->
                    if (s.sRaw.isNotBlank()) dupEntries.add(Triple(i, "s", toFullHuman(s.sRaw, s.sAmPm)))
                    if (s.eRaw.isNotBlank()) dupEntries.add(Triple(i, "e", toFullHuman(s.eRaw, s.eAmPm)))
                }
                val timeToSlots = dupEntries.groupBy({ it.third }, { it.first to it.second })
                fun dupMsg(i: Int, field: String): String? {
                    val slot = multiSlots[i]
                    val raw = if (field == "s") slot.sRaw else slot.eRaw
                    if (raw.isBlank()) return null
                    val k = if (field == "s") toFullHuman(slot.sRaw, slot.sAmPm) else toFullHuman(slot.eRaw, slot.eAmPm)
                    val others = timeToSlots[k]?.filter { !(it.first == i && it.second == field) } ?: return null
                    if (others.isEmpty()) return null
                    val labels = others.map { (oi, of) -> "#${oi + 1} ${if (of == "s") "start" else "end"}" }
                    return "same as " + labels.joinToString(", ")
                }
                multiSlots.forEachIndexed { i, slot ->
                    Text("#${i + 1}", color = CyanAccent, fontWeight = FontWeight.Bold, fontSize = 12.sp)
                    val sMsg = dupMsg(i, "s"); val eMsg = dupMsg(i, "e")
                    val sDup = sMsg != null; val eDup = eMsg != null
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        OutlinedTextField(value = slot.sRaw, onValueChange = { slot.sRaw = it; err = "" },
                            label = { Text("Start HH:MM", color = Color.White.copy(alpha = 0.54f)) }, singleLine = true,
                            isError = sDup,
                            shape = RoundedCornerShape(8.dp), colors = OutlinedTextFieldDefaults.colors(
                                focusedBorderColor = if (sDup) RedAcc else CyanAccent,
                                unfocusedBorderColor = if (sDup) RedAcc else Color.White.copy(alpha = 0.24f),
                                errorBorderColor = RedAcc, errorTextColor = Color.White, errorLabelColor = RedAcc, errorCursorColor = RedAcc,
                                focusedTextColor = Color.White, unfocusedTextColor = Color.White),
                            modifier = Modifier.weight(1f))
                        AmPmToggle(slot.sAmPm) { slot.sAmPm = it }
                    }
                    if (sMsg != null) Text(sMsg, color = RedAcc, fontSize = 11.sp)
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        OutlinedTextField(value = slot.eRaw, onValueChange = { slot.eRaw = it; err = "" },
                            label = { Text("End HH:MM", color = Color.White.copy(alpha = 0.54f)) }, singleLine = true,
                            isError = eDup,
                            shape = RoundedCornerShape(8.dp), colors = OutlinedTextFieldDefaults.colors(
                                focusedBorderColor = if (eDup) RedAcc else CyanAccent,
                                unfocusedBorderColor = if (eDup) RedAcc else Color.White.copy(alpha = 0.24f),
                                errorBorderColor = RedAcc, errorTextColor = Color.White, errorLabelColor = RedAcc, errorCursorColor = RedAcc,
                                focusedTextColor = Color.White, unfocusedTextColor = Color.White),
                            modifier = Modifier.weight(1f))
                        AmPmToggle(slot.eAmPm) { slot.eAmPm = it }
                    }
                    if (eMsg != null) Text(eMsg, color = RedAcc, fontSize = 11.sp)
                    Text("Days", color = Color.White.copy(alpha = 0.54f), fontSize = 12.sp)
                    DayChips(slot.days) { d -> slot.days = if (slot.days.contains(d)) slot.days - d else slot.days + d }
                }
                if (err.isNotEmpty()) Text(err, color = RedAcc, fontSize = 12.sp)
                val editGroupCanSave = run {
                    val n = rName.trim()
                    if (n.isEmpty() || n.contains("_")) return@run false
                    if (n != req.group && req.existing.contains(n)) return@run false
                    if (multiSlots.isEmpty()) return@run false
                    val allTimes = mutableListOf<String>()
                    for (slot in multiSlots) {
                        if (slot.days.isEmpty()) return@run false
                        val sT = toFullHuman(slot.sRaw, slot.sAmPm); val eT = toFullHuman(slot.eRaw, slot.eAmPm)
                        val sM = toMinute(sT); val eM = toMinute(eT)
                        if (sM == null || eM == null || sM >= eM) return@run false
                        allTimes.add(sT); allTimes.add(eT)
                    }
                    if (allTimes.size != allTimes.distinct().size) return@run false
                    true
                }
                Button(
                    onClick = {
                        val n = rName.trim()
                        val built = multiSlots.map { s ->
                            Triple(toFullHuman(s.sRaw, s.sAmPm), toFullHuman(s.eRaw, s.eAmPm), s.days.joinToString(","))
                        }
                        req.cb(n, rDesc.trim(), built); dlg.editGroupReq = null
                    },
                    enabled = editGroupCanSave,
                    colors = ButtonDefaults.buttonColors(containerColor = CyanAccent, disabledContainerColor = Color.White.copy(alpha = 0.12f)),
                    modifier = Modifier.fillMaxWidth()
                ) { Text("Save", color = if (editGroupCanSave) Color.Black else Color.White.copy(alpha = 0.38f), fontWeight = FontWeight.Bold) }
            }
            }
        }
    }

    if (showLineDraw) {
        LineDrawScreen(
            onSave = { lines -> pendingLines = lines },
            onCancel = { showLineDraw = false }
        )
        pendingLines?.let { lines ->
            LocationNameDialog(
                existing = locRems.map { it.name },
                onOk = { name, desc ->
                    scope.launch {
                        withContext(Dispatchers.IO) { LocationRem.add(name, lines, desc) }
                        LocationTracker.reload()
                        load()
                        pendingLines = null
                        showLineDraw = false
                    }
                },
                onCancel = { pendingLines = null }
            )
        }
        return
    }

    Scaffold(
        containerColor = DarkBg,
        snackbarHost   = { SnackbarHost(snackbar) }
    ) { padding ->
        if (currentTopic >= 0 && currentTopic < topics.size) {
            StuffsScreen(
                topic      = topics[currentTopic],
                inMoveMode = moveMode,
                onSave = { updated ->
                    val mut = topics.toMutableList()
                    mut[currentTopic] = updated
                    topics = mut
                    scope.launch { withContext(Dispatchers.IO) { saveTopics(topics) } }
                },
                onBack = { currentTopic = -1 }
            )
            return@Scaffold
        }
        Column(Modifier.fillMaxSize().padding(padding)) {
            Row(
                Modifier.fillMaxWidth().padding(horizontal = 12.dp).padding(top = 36.dp, bottom = 10.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                CircleIconBtn(Icons.Default.ArrowBack, onClick = onBack)
                Spacer(Modifier.weight(1f))
                TopicsPill(mode) { mode = it }
                Spacer(Modifier.weight(1f))
                if (mode == "rem") {
                    CircleIconBtn(
                        if (reloading) Icons.Default.HourglassEmpty else Icons.Default.Refresh,
                        tint = if (reloading) Color.White.copy(alpha = 0.38f) else CyanAccent,
                        onClick = { reloadRem() }
                    )
                    Spacer(Modifier.width(8.dp))
                }
                if (mode == "tools") {
                    CircleIconBtn(
                        if (moveMode) Icons.Default.Check else Icons.Default.SwapVert,
                        tint = if (moveMode) GreenAcc else CyanAccent,
                        onClick = {
                            if (!moveMode) { moveMode = true }
                            else {
                                scope.launch {
                                    val sure = dlg.showConfirmDialog("Save changes?", "Save the new order?")
                                    if (sure) { saveTops(); moveMode = false }
                                }
                            }
                        }
                    )
                    Spacer(Modifier.width(8.dp))
                }
                CircleIconBtn(Icons.Default.Add, tint = CyanAccent, onClick = {
                    scope.launch {
                        if (mode == "tools") {
                            val name = dlg.showNameDialog("New Topic", "e.g. Church",
                                existingNames = topics.map { it.name })
                            if (name != null) { topics = topics + Topic(name); saveTops() }
                        } else {
                            val kind = dlg.showActionSheet("New reminder", listOf("Time", "Location"))
                            if (kind == "Location") {
                                showLineDraw = true
                            } else if (kind == "Time") {
                            dlg.showAddReminderDialog(
                                existingNames = reminders.map { it.name },
                                onSave = { name, desc, times ->
                                    authStatus  = "saving"
                                    showAuthDlg = true
                                    if (times.size == 1) {
                                        val (sTime, eTime, date) = times[0]
                                        device.admin.Reminders.add(name, desc, sTime, eTime, date) { ok, reason ->
                                            authStatus = if (ok) "saved" else "saving failed: $reason"
                                            if (ok) load()
                                            scope.launch { kotlinx.coroutines.delay(1200); showAuthDlg = false }
                                        }
                                    } else {
                                        device.admin.Reminders.addMultiple(name, desc, times) { ok, reason ->
                                            authStatus = if (ok) "saved" else "saving failed: $reason"
                                            if (ok) load()
                                            scope.launch { kotlinx.coroutines.delay(1200); showAuthDlg = false }
                                        }
                                    }
                                }
                            )
                            }
                        }
                    }
                })
            }
            Box(Modifier.weight(1f)) {
                if (loading) {
                    CircularProgressIndicator(color = CyanAccent, modifier = Modifier.align(Alignment.Center))
                } else if (mode == "tools") {
                    ToolsTab(
                        topics   = topics,
                        moveMode = moveMode,
                        onReorder = { from, to ->
                            val mut = topics.toMutableList()
                            val item = mut.removeAt(from)
                            mut.add(to, item)
                            topics = mut
                        },
                        onTopicTap       = { idx -> currentTopic = idx },
                        onTopicLongPress = { idx ->
                            if (!moveMode) scope.launch {
                                val action = dlg.showActionSheet(topics[idx].name, listOf("Edit","Erase"))
                                when (action) {
                                    "Edit" -> {
                                        val newName = dlg.showNameDialog("Edit Topic", topics[idx].name,
                                            existingNames = topics.mapIndexed { i,t -> if(i!=idx) t.name else "" })
                                        if (newName != null && newName != topics[idx].name) {
                                            val mut = topics.toMutableList()
                                            mut[idx] = mut[idx].copy(name = newName)
                                            topics = mut; saveTops()
                                        }
                                    }
                                    "Erase" -> {
                                        val sure = dlg.showConfirmDialog("Erase Topic?",
                                            "Delete \"${topics[idx].name}\" and everything inside it?")
                                        if (sure) { topics = topics.toMutableList().also { it.removeAt(idx) }; saveTops() }
                                    }
                                }
                            }
                        },
                        onSave = { saveTops() }
                    )
                } else {
                    RemTab(
                        reminders = reminders,
                        locRems = locRems,
                        onLongPressLoc = { loc ->
                            scope.launch {
                                val sure = dlg.showConfirmDialog("Erase Reminder?", "Delete \"${loc.name}\"?")
                                if (sure) {
                                    withContext(Dispatchers.IO) { LocationRem.erase(loc.name) }
                                    LocationTracker.reload()
                                    load()
                                }
                            }
                        },
                        onTap = { rem -> descRem = rem },
                        onSwipeSingle = { rem ->
                            scope.launch {
                                val result = authCall("Authenticating") { cb ->
                                    device.admin.Reminders.authFinish(rem.name, cb)
                                }
                                if (result == "success") load()
                                else if (result == "not_time") snackbar.showSnackbar("it is not time")
                            }
                        },
                        onSwipeGroup = { group ->
                            scope.launch {
                                val next = reminders.filter { it.group == group && it.checked != "true" }
                                    .minByOrNull { it.name.substringAfterLast("_").toIntOrNull() ?: Int.MAX_VALUE }
                                if (next != null) {
                                    val result = authCall("Authenticating") { cb ->
                                        device.admin.Reminders.authFinish(next.name, cb)
                                    }
                                    if (result == "success") load()
                                    else if (result == "not_time") snackbar.showSnackbar("it is not time")
                                }
                            }
                        },
                        onLongPressSingle = { rem ->
                            scope.launch {
                                val action = dlg.showActionSheet(rem.name, listOf("Edit","Erase"))
                                when (action) {
                                    "Edit" -> {
                                        val result = authCall("Authenticating") { cb ->
                                            device.admin.Reminders.authOnly(rem.name, cb)
                                        }
                                        if (result == "no_security") snackbar.showSnackbar("no security set")
                                        if (result == "success") {
                                            dlg.showEditReminderDialog(
                                                rem           = rem,
                                                existingNames = reminders.mapNotNull { r -> if (r.name != rem.name) r.name else null },
                                                onSave        = { oldName, newName, desc, sTime, eTime, date ->
                                                    val (ok, reason) = device.admin.Reminders.update(oldName, newName, desc, sTime, eTime, date)
                                                    if (ok) {
                                                        load()
                                                        scope.launch { snackbar.showSnackbar("Updated") }
                                                    } else {
                                                        scope.launch { snackbar.showSnackbar("Update failed: $reason") }
                                                    }
                                                }
                                            )
                                        }
                                    }
                                    "Erase" -> {
                                        val sure = dlg.showConfirmDialog("Erase Reminder?", "Delete \"${rem.name}\"?")
                                        if (sure) {
                                            val result = authCall("Authenticating") { cb ->
                                                device.admin.Reminders.authErase(rem.name, cb)
                                            }
                                            if (result == "success") load()
                                        }
                                    }
                                }
                            }
                        },
                        onLongPressGroup = { group ->
                            scope.launch {
                                val action = dlg.showActionSheet(group, listOf("Edit","Erase"))
                                when (action) {
                                    "Edit" -> {
                                        val result = authCall("Authenticating") { cb ->
                                            device.admin.Reminders.authOnly("${group}_1", cb)
                                        }
                                        if (result == "no_security") snackbar.showSnackbar("no security set")
                                        if (result == "success") {
                                            val members = reminders.filter { it.group == group }
                                                .sortedBy { it.name.substringAfterLast("_").toIntOrNull() ?: 0 }
                                            val slots = members.map { Triple(it.sTime, it.eTime, it.date) }
                                            val desc  = members.firstOrNull()?.desc ?: ""
                                            dlg.showEditGroupDialog(
                                                group         = group,
                                                desc          = desc,
                                                slots         = slots,
                                                existingNames = reminders.mapNotNull { r -> if (r.group != group) r.group.ifEmpty { r.name } else null }
                                            ) { newGroup, newDesc, times ->
                                                scope.launch {
                                                    val (ok, reason) = withContext(Dispatchers.IO) {
                                                        device.admin.Reminders.updateGroup(group, newGroup, newDesc, times)
                                                    }
                                                    if (ok) {
                                                        load()
                                                        snackbar.showSnackbar("Updated")
                                                    } else {
                                                        snackbar.showSnackbar("Update failed: $reason")
                                                    }
                                                }
                                            }
                                        }
                                    }
                                    "Erase" -> {
                                        val sure = dlg.showConfirmDialog("Erase Reminder?", "Delete \"$group\" (all parts)?")
                                        if (sure) {
                                            val result = authCall("Authenticating") { cb ->
                                                device.admin.Reminders.authEraseGroup(group, cb)
                                            }
                                            if (result == "success") load()
                                        }
                                    }
                                }
                            }
                        }
                    )
                }
            }
        }
    }
}

// ── tabs ─────────────────────────────────────────────────────────────────────

// function:ToolsTab — topic list; drag-to-reorder in move mode. calls: TopicCard.
@Composable
fun ToolsTab(
    topics: List<Topic>, moveMode: Boolean,
    onReorder: (Int, Int) -> Unit,
    onTopicTap: (Int) -> Unit,
    onTopicLongPress: (Int) -> Unit,
    onSave: () -> Unit
) {
    if (topics.isEmpty()) {
        Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
            Text("No topics yet — tap + to add one", color = Color.White.copy(alpha = 0.54f))
        }; return
    }

    val dragIndex     = remember { mutableIntStateOf(-1) }
    val dragOffsetPx  = remember { mutableFloatStateOf(0f) }
    val density       = androidx.compose.ui.platform.LocalDensity.current
    val realHeightPx  = remember { mutableFloatStateOf(0f) }
    val itemHeightPx  = if (realHeightPx.floatValue > 0f) realHeightPx.floatValue + with(density) { 12.dp.toPx() } else with(density) { 88.dp.toPx() }

    Column(
        Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(16.dp)
    ) {
        topics.forEachIndexed { idx, topic ->
            val isDragging = moveMode && dragIndex.intValue == idx
            val hoverIdx = if (dragIndex.intValue >= 0) (dragIndex.intValue + (dragOffsetPx.floatValue / itemHeightPx).toInt()).coerceIn(0, topics.size - 1) else -1
            val slideTarget = when {
                hoverIdx < 0 || isDragging -> 0f
                dragIndex.intValue < idx && idx <= hoverIdx -> -itemHeightPx
                dragIndex.intValue > idx && idx >= hoverIdx -> itemHeightPx
                else -> 0f
            }
            val slidePx by androidx.compose.animation.core.animateFloatAsState(slideTarget, if (dragIndex.intValue >= 0) androidx.compose.animation.core.tween(250) else androidx.compose.animation.core.snap(), label = "cardSlide")






            Box(
                modifier = Modifier
                    .fillMaxWidth()

                    .onSizeChanged { realHeightPx.floatValue = it.height.toFloat() }
                    .then(if (moveMode) Modifier.pointerInput(idx, itemHeightPx) {
                        detectDragGesturesAfterLongPress(
                            onDragStart = {
                                dragIndex.intValue    = idx
                                dragOffsetPx.floatValue = 0f
                            },
                            onDrag = { _, drag ->
                                dragOffsetPx.floatValue += drag.y
                            },
                            onDragEnd = {
                                val to = (dragIndex.intValue +
                                    (dragOffsetPx.floatValue / itemHeightPx).toInt())
                                    .coerceIn(0, topics.size - 1)
                                if (to != dragIndex.intValue) onReorder(dragIndex.intValue, to)
                                dragIndex.intValue      = -1
                                dragOffsetPx.floatValue = 0f
                            },
                            onDragCancel = {
                                dragIndex.intValue      = -1
                                dragOffsetPx.floatValue = 0f
                            }
                        )
                    } else Modifier)
                    .then(if (moveMode) Modifier.offset {
                        IntOffset(0, if (isDragging) dragOffsetPx.floatValue.toInt() else slidePx.toInt())
                    } else Modifier)
            ) {
                TopicCard(
                    topic       = topic,
                    inMoveMode  = moveMode,
                    isDragging  = isDragging,
                    onTap       = { onTopicTap(idx) },
                    onLongPress = { if (!moveMode) onTopicLongPress(idx) }
                )
            }


            Spacer(Modifier.height(12.dp))
        }
    }
}

// function:TopicCard — one topic card: name + stuff count, drag highlight in move mode. calls: onTap, onLongPress.
@Composable
fun TopicCard(topic: Topic, inMoveMode: Boolean, isDragging: Boolean = false, onTap: () -> Unit, onLongPress: () -> Unit) {
    Surface(
        color  = if (isDragging) CyanAccent.copy(alpha = 0.18f) else Color(0xFF1A1A1A),
        shape  = RoundedCornerShape(12.dp),
        border = if (isDragging) androidx.compose.foundation.BorderStroke(1.dp, CyanAccent) else null,
        modifier = Modifier.fillMaxWidth()
            .then(if (!inMoveMode) Modifier.pointerInput(topic.name) {
                detectTapGestures(onTap = { onTap() }, onLongPress = { onLongPress() })
            } else Modifier.pointerInput(topic.name) {
                detectTapGestures(onTap = { onTap() })
            })
    ) {
        Row(
            Modifier.padding(horizontal = 16.dp, vertical = 12.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Column(Modifier.weight(1f)) {
                Text(topic.name, color = Color.White, fontWeight = FontWeight.Bold)
                Text("${topic.stuffs.size} stuff${if(topic.stuffs.size==1) "" else "s"}",
                    color = Color.White.copy(alpha = 0.54f), fontSize = 13.sp)
            }
            if (inMoveMode) {
                Icon(Icons.Default.DragHandle, null, tint = CyanAccent.copy(alpha = 0.6f), modifier = Modifier.size(20.dp))
            }
        }
    }
}

// data class:RemDisplayItem — a single reminder, or a "multiple" group rendered as one fraction card. calls: nothing.
sealed class RemDisplayItem {
    data class Single(val rem: ReminderUi) : RemDisplayItem()
    data class Group(val groupName: String, val desc: String, val done: Int, val total: Int, val allChecked: Boolean, val sTime: String = "", val eTime: String = "", val date: String = "") : RemDisplayItem()
}

// function:RemTab — reminder list; groups "multiple" reminders into one fraction card. calls: ReminderCard, GroupReminderCard.
@Composable
fun RemTab(
    reminders: List<ReminderUi>,
    locRems: List<LocationRemEntry>,
    onLongPressLoc: (LocationRemEntry) -> Unit,
    onTap: (ReminderUi) -> Unit,
    onSwipeSingle: (ReminderUi) -> Unit,
    onSwipeGroup: (String) -> Unit,
    onLongPressSingle: (ReminderUi) -> Unit,
    onLongPressGroup: (String) -> Unit
) {
    if (reminders.isEmpty() && locRems.isEmpty()) {
        Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
            Text("No reminders yet — tap + to add one", color = Color.White.copy(alpha = 0.54f))
        }; return
    }
    val singles = reminders.filter { !it.multiple }
    val grouped = reminders.filter { it.multiple }.groupBy { it.group }
    val items: List<RemDisplayItem> = singles.map { RemDisplayItem.Single(it) } +
        grouped.map { (group, members) ->
            val done = members.count { it.checked == "true" }
            val earliestStart = members.minByOrNull { toMinute(it.sTime) ?: Int.MAX_VALUE }?.sTime ?: ""
            val latestEnd = members.maxByOrNull { toMinute(it.eTime) ?: -1 }?.eTime ?: ""
            val allDays = members.flatMap { it.date.split(",") }.filter { it.isNotEmpty() }.distinct()
            RemDisplayItem.Group(group, members.firstOrNull()?.desc ?: "", done, members.size, done == members.size, earliestStart, latestEnd, allDays.joinToString(","))
        }
    LazyColumn(contentPadding = PaddingValues(16.dp)) {
        items(items, key = { it2 -> when (it2) { is RemDisplayItem.Single -> it2.rem.name; is RemDisplayItem.Group -> "group:${it2.groupName}" } }) { item ->
            when (item) {
                is RemDisplayItem.Single -> {
                    val rem = item.rem
                    val swipeStateHolder = remember { arrayOfNulls<SwipeToDismissBoxState>(1) }
                    val swipeWidthHolder = remember { floatArrayOf(0f) }
                    val dismissState = rememberSwipeToDismissBoxState(
                        confirmValueChange = { value ->
                            val travel = swipeStateHolder[0]?.let { kotlin.math.abs(it.requireOffset()) } ?: Float.MAX_VALUE
                            if (value != SwipeToDismissBoxValue.Settled && travel >= swipeWidthHolder[0] * 0.6f) { onSwipeSingle(rem); false } else false
                        },
                        positionalThreshold = { totalDistance ->
                            swipeWidthHolder[0] = totalDistance
                            totalDistance * 0.6f
                        }
                    )
                    SwipeToDismissBox(
                        enableDismissFromStartToEnd = rem.checked != "true",
                        enableDismissFromEndToStart = rem.checked != "true",
                        state = dismissState,
                        backgroundContent = {
                            Box(Modifier.fillMaxSize().background(GreenAcc.copy(alpha = 0.3f), RoundedCornerShape(12.dp)),
                                contentAlignment = Alignment.CenterStart) {
                                Icon(Icons.Default.CheckCircle, null, tint = GreenAcc,
                                    modifier = Modifier.padding(start = 20.dp))
                            }
                        }
                    ) {
                        swipeStateHolder[0] = dismissState
                        ReminderCard(rem, onTap = { onTap(rem) }, onLongPress = { onLongPressSingle(rem) })
                    }
                }
                is RemDisplayItem.Group -> {
                    val swipeStateHolder = remember { arrayOfNulls<SwipeToDismissBoxState>(1) }
                    val swipeWidthHolder = remember { floatArrayOf(0f) }
                    val dismissState = rememberSwipeToDismissBoxState(
                        confirmValueChange = { value ->
                            val travel = swipeStateHolder[0]?.let { kotlin.math.abs(it.requireOffset()) } ?: Float.MAX_VALUE
                            if (value != SwipeToDismissBoxValue.Settled && travel >= swipeWidthHolder[0] * 0.6f) { onSwipeGroup(item.groupName); false } else false
                        },
                        positionalThreshold = { totalDistance ->
                            swipeWidthHolder[0] = totalDistance
                            totalDistance * 0.6f
                        }
                    )
                    SwipeToDismissBox(
                        enableDismissFromStartToEnd = !item.allChecked,
                        enableDismissFromEndToStart = !item.allChecked,
                        state = dismissState,
                        backgroundContent = {
                            Box(Modifier.fillMaxSize().background(GreenAcc.copy(alpha = 0.3f), RoundedCornerShape(12.dp)),
                                contentAlignment = Alignment.CenterStart) {
                                Icon(Icons.Default.CheckCircle, null, tint = GreenAcc,
                                    modifier = Modifier.padding(start = 20.dp))
                            }
                        }
                    ) {
                        swipeStateHolder[0] = dismissState
                        GroupReminderCard(
                            item,
                            onTap = { onTap(ReminderUi(item.groupName, item.desc, "", "", "", if (item.allChecked) "true" else "false", multiple = true, group = item.groupName, count = item.total)) },
                            onLongPress = { onLongPressGroup(item.groupName) }
                        )
                    }
                }
            }
            Spacer(Modifier.height(12.dp))
        }
        items(locRems, key = { "loc:" + it.name }) { loc ->
            LocationRemCard(loc, onLongPress = { onLongPressLoc(loc) })
            Spacer(Modifier.height(12.dp))
        }
    }
}

// function:LocationRemCard — one location reminder card: pin icon + name, long-press asks to erase. calls: onLongPress.
@Composable
fun LocationRemCard(loc: LocationRemEntry, onLongPress: () -> Unit) {
    Surface(
        color  = Color(0xFF1A1A1A),
        shape  = RoundedCornerShape(12.dp),
        modifier = Modifier.fillMaxWidth()
            .pointerInput(loc.name) { detectTapGestures(onLongPress = { onLongPress() }) }
    ) {
        Row(Modifier.padding(horizontal = 16.dp, vertical = 12.dp), verticalAlignment = Alignment.CenterVertically) {
            Icon(Icons.Default.LocationOn, null, tint = CyanAccent.copy(alpha = 0.7f), modifier = Modifier.size(20.dp))
            Spacer(Modifier.width(12.dp))
            Column(Modifier.weight(1f)) {
                Text(loc.name, color = Color.White, fontWeight = FontWeight.Bold)
                Text("Location", color = Color.White.copy(alpha = 0.54f), fontSize = 12.sp)
            }
        }
    }
}

// function:FractionRing — small ring split into `total` equal segments, `done` of them filled green. calls: Canvas.
@Composable
fun FractionRing(done: Int, total: Int, size: androidx.compose.ui.unit.Dp = 20.dp) {
    androidx.compose.foundation.Canvas(modifier = Modifier.size(size)) {
        val strokeWidth = size.toPx() * 0.22f
        val gapDeg = if (total > 1) 6f else 0f
        val sweepEach = 360f / total - gapDeg
        var start = -90f
        for (i in 0 until total) {
            drawArc(
                color = if (i < done) GreenAcc else Color.White.copy(alpha = 0.18f),
                startAngle = start,
                sweepAngle = sweepEach,
                useCenter = false,
                style = androidx.compose.ui.graphics.drawscope.Stroke(width = strokeWidth, cap = androidx.compose.ui.graphics.StrokeCap.Round)
            )
            start += 360f / total
        }
    }
}

// function:GroupReminderCard — one card for a "multiple" reminder group: fraction ring + name + done/total. calls: FractionRing, onTap, onLongPress.
@Composable
fun GroupReminderCard(item: RemDisplayItem.Group, onTap: () -> Unit, onLongPress: () -> Unit) {
    val checked = item.allChecked
    Surface(
        color  = if (checked) Color(0xFF0E2812) else Color(0xFF1A1A1A),
        shape  = RoundedCornerShape(12.dp),
        border = if (checked) BorderStroke(1.dp, GreenAcc.copy(alpha = 0.5f)) else null,
        modifier = Modifier.fillMaxWidth()
            .pointerInput(item.groupName) { detectTapGestures(onTap = { onTap() }, onLongPress = { onLongPress() }) }
    ) {
        Row(Modifier.padding(horizontal = 16.dp, vertical = 12.dp), verticalAlignment = Alignment.CenterVertically) {
            FractionRing(item.done, item.total)
            Spacer(Modifier.width(12.dp))
            Column(Modifier.weight(1f)) {
                Text(item.groupName, color = if (checked) GreenAcc else Color.White, fontWeight = FontWeight.Bold)
                Text("${shortTime(item.sTime)} – ${shortTime(item.eTime)}  ·  ${item.date}  ·  ${item.done}/${item.total} done",
                    color = if (checked) GreenAcc.copy(alpha = 0.7f) else Color.White.copy(alpha = 0.54f),
                    fontSize = 12.sp)
            }
        }
    }
}

// function:ReminderCard — one reminder card: check icon + name + time/days. calls: onTap, onLongPress.
@Composable
fun ReminderCard(rem: ReminderUi, onTap: () -> Unit, onLongPress: () -> Unit) {
    val checked = rem.checked == "true"
    Surface(
        color  = if (checked) Color(0xFF0E2812) else Color(0xFF1A1A1A),
        shape  = RoundedCornerShape(12.dp),
        border = if (checked) BorderStroke(1.dp, GreenAcc.copy(alpha = 0.5f)) else null,
        modifier = Modifier.fillMaxWidth()
            .pointerInput(rem.name) { detectTapGestures(onTap = { onTap() }, onLongPress = { onLongPress() }) }
    ) {
        Row(Modifier.padding(horizontal = 16.dp, vertical = 12.dp), verticalAlignment = Alignment.CenterVertically) {
            Icon(
                if (checked) Icons.Default.CheckCircle else Icons.Default.RadioButtonUnchecked,
                null, tint = if (checked) GreenAcc else CyanAccent.copy(alpha = 0.7f),
                modifier = Modifier.size(20.dp)
            )
            Spacer(Modifier.width(12.dp))
            Column(Modifier.weight(1f)) {
                Text(rem.name, color = if (checked) GreenAcc else Color.White, fontWeight = FontWeight.Bold)
                Text("${shortTime(rem.sTime)} – ${shortTime(rem.eTime)}  ·  ${rem.date}",
                    color = if (checked) GreenAcc.copy(alpha = 0.7f) else Color.White.copy(alpha = 0.54f),
                    fontSize = 12.sp)
            }
        }
    }
}

// ── small UI helpers ──────────────────────────────────────────────────────────

// function:CircleIconBtn — circular outlined icon button. calls: onClick.
@Composable
fun CircleIconBtn(icon: androidx.compose.ui.graphics.vector.ImageVector, tint: Color = Color.White, onClick: () -> Unit) {
    Box(
        Modifier.size(40.dp)
            .border(1.dp, tint.copy(alpha = 0.6f), CircleShape)
            .background(Color(0xFF1A1A1A), CircleShape)
            .clickable { onClick() },
        contentAlignment = Alignment.Center
    ) { Icon(icon, null, tint = tint, modifier = Modifier.size(18.dp)) }
}

// function:TopicsPill — sliding Tools/Rem animated pill switcher. calls: onMode.
@Composable
fun TopicsPill(mode: String, onMode: (String) -> Unit) {
    val isTools = mode == "tools"
    val dragFrac = remember { mutableStateOf<Float?>(null) }
    val thumbOffset by androidx.compose.animation.core.animateFloatAsState(
        targetValue = dragFrac.value ?: (if (isTools) 0f else 1f),
        animationSpec = if (dragFrac.value != null) androidx.compose.animation.core.snap() else androidx.compose.animation.core.tween(durationMillis = 250),
        label = "pillThumb"
    )
    BoxWithConstraints(
        Modifier.width(160.dp).height(36.dp)
            .border(1.dp, Color.White.copy(alpha = 0.24f), RoundedCornerShape(20.dp))
            .background(Color(0xFF1A1A1A), RoundedCornerShape(20.dp))
            .padding(3.dp)
            .pointerInput(mode) {
                detectHorizontalDragGestures(
                    onDragStart = { dragFrac.value = if (isTools) 0f else 1f },
                    onHorizontalDrag = { _, dragAmount ->
                        dragFrac.value = ((dragFrac.value ?: 0f) + dragAmount / (size.width / 2f)).coerceIn(0f, 1f)
                    },
                    onDragEnd = {
                        onMode(if ((dragFrac.value ?: 0f) > 0.5f) "rem" else "tools")
                        dragFrac.value = null
                    },
                    onDragCancel = { dragFrac.value = null }
                )
            }
    ) {
        val halfWidthDp = maxWidth / 2
        Box(
            Modifier
                .offset(x = halfWidthDp * thumbOffset)
                .fillMaxWidth(0.5f).fillMaxHeight()
                .background(CyanAccent, RoundedCornerShape(17.dp))
        )
        Row(Modifier.fillMaxSize()) {
            listOf("Tools","Rem").forEachIndexed { i, label ->
                val active = (i == 0) == isTools
                Box(
                    Modifier.weight(1f).fillMaxHeight().clickable { onMode(if(i==0) "tools" else "rem") },
                    contentAlignment = Alignment.Center
                ) {
                    Text(label, color = if (active) Color.Black else Color.White.copy(alpha = 0.54f),
                        fontSize = 13.sp, fontWeight = FontWeight.Bold)
                }
            }
        }
    }
}

// ── dialogs (suspend helpers) ─────────────────────────────────────────────────

// function:showConfirmDialog — sets confirmReq slot + suspends until cb fires, returns bool. calls: confirmReq.
suspend fun TopicsScreenScope.showConfirmDialog(title: String, msg: String): Boolean =
    suspendCancellableCoroutine { cont ->
        confirmReq = ConfirmReq(title, msg) { result ->
            confirmReq = null
            if (!cont.isCompleted) cont.resume(result)
        }
    }

// function:showNameDialog — sets nameReq slot + suspends until cb fires, returns string or null. calls: nameReq.
suspend fun TopicsScreenScope.showNameDialog(title: String, hint: String, existingNames: List<String> = emptyList()): String? =
    suspendCancellableCoroutine { cont ->
        nameReq = NameReq(title, hint, existingNames) { result ->
            nameReq = null
            if (!cont.isCompleted) cont.resume(result)
        }
    }

// function:showActionSheet — sets actionReq slot + suspends until cb fires, returns action or null. calls: actionReq.
suspend fun TopicsScreenScope.showActionSheet(label: String, actions: List<String>): String? =
    suspendCancellableCoroutine { cont ->
        actionReq = ActionReq(label, actions) { result ->
            actionReq = null
            if (!cont.isCompleted) cont.resume(result)
        }
    }

// function:showAddReminderDialog — sets addRemReq slot + suspends until cb fires. calls: addRemReq.
suspend fun TopicsScreenScope.showAddReminderDialog(existingNames: List<String>, onSave: (String, String, List<Triple<String, String, String>>) -> Unit) =
    suspendCancellableCoroutine<Unit> { cont ->
        addRemReq = AddRemReq(existingNames) { n, desc, times ->
            addRemReq = null
            onSave(n, desc, times)
            if (!cont.isCompleted) cont.resume(Unit)
        }
        cont.invokeOnCancellation { addRemReq = null }
    }

// function:showEditReminderDialog — sets editRemReq slot + suspends until cb fires. calls: editRemReq.
suspend fun TopicsScreenScope.showEditReminderDialog(rem: ReminderUi, existingNames: List<String>, onSave: (String, String, String, String, String, String) -> Unit) =
    suspendCancellableCoroutine<Unit> { cont ->
        editRemReq = EditRemReq(rem, existingNames) { old, n, desc, sT, eT, date ->
            editRemReq = null
            onSave(old, n, desc, sT, eT, date)
            if (!cont.isCompleted) cont.resume(Unit)
        }
        cont.invokeOnCancellation { editRemReq = null }
    }

// function:showEditGroupDialog — sets editGroupReq slot + suspends until cb fires. calls: editGroupReq.
suspend fun TopicsScreenScope.showEditGroupDialog(group: String, desc: String, slots: List<Triple<String, String, String>>, existingNames: List<String>, onSave: (String, String, List<Triple<String, String, String>>) -> Unit) =
    suspendCancellableCoroutine<Unit> { cont ->
        editGroupReq = EditGroupReq(group, desc, slots, existingNames) { n, d, times ->
            editGroupReq = null
            onSave(n, d, times)
            if (!cont.isCompleted) cont.resume(Unit)
        }
        cont.invokeOnCancellation { editGroupReq = null }
    }

// function:StuffsScreen — shows stuffs inside a topic, add/edit/delete stuffs. calls: onSave, onBack, HideBarsInDialog.
@Composable
fun StuffsScreen(topic: Topic, onSave: (Topic) -> Unit, onBack: () -> Unit, inMoveMode: Boolean = false) {
    val snackbar = remember { SnackbarHostState() }
    var stuffs   by remember { mutableStateOf(topic.stuffs.toMutableList()) }
    var showAdd  by remember { mutableStateOf(false) }
    var inputVal by remember { mutableStateOf("") }
    var inputErr by remember { mutableStateOf("") }

    fun save() { onSave(topic.copy(stuffs = stuffs)) }

    if (showAdd) {
        AlertDialog(
            onDismissRequest = { showAdd = false; inputVal = ""; inputErr = "" },
            containerColor   = Color(0xFF1A1A1A),
            title = { Text("New Stuff", color = Color.White, fontWeight = FontWeight.Bold) },
            text  = {
                Column {
                    OutlinedTextField(
                        value = inputVal, onValueChange = { inputVal = it; inputErr = "" },
                        placeholder = { Text("Stuff name…", color = Color.White.copy(alpha = 0.38f)) },
                        singleLine  = true,
                        colors = OutlinedTextFieldDefaults.colors(
                            focusedBorderColor   = CyanAccent,
                            unfocusedBorderColor = Color.White.copy(alpha = 0.24f),
                            focusedTextColor     = Color.White,
                            unfocusedTextColor   = Color.White
                        )
                    )
                    HideBarsInDialog()
                    if (inputErr.isNotEmpty())
                        Text(inputErr, color = RedAcc, fontSize = 12.sp)
                }
            },
            confirmButton = {
                TextButton(onClick = {
                    val v = inputVal.trim()
                    when {
                        v.isEmpty() -> inputErr = "Can't be empty"
                        showAdd && stuffs.contains(v) -> inputErr = "Already exists"
                        else -> {
                            stuffs.add(v)
                            stuffs = stuffs.toMutableList()
                            save()
                            showAdd = false; inputVal = ""; inputErr = ""
                        }
                    }
                }) { Text("OK", color = CyanAccent, fontWeight = FontWeight.Bold) }
            },
            dismissButton = {
                TextButton(onClick = { showAdd = false; inputVal = ""; inputErr = "" }) {
                    Text("Cancel", color = Color.White.copy(alpha = 0.54f))
                }
            }
        )
    }

    Scaffold(
        containerColor = DarkBg,
        snackbarHost   = { SnackbarHost(snackbar) }
    ) { padding ->
        Column(Modifier.fillMaxSize().padding(padding)) {
            Row(
                Modifier.fillMaxWidth().padding(horizontal = 12.dp).padding(top = 36.dp, bottom = 10.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                CircleIconBtn(Icons.Default.ArrowBack, onClick = onBack)
                Spacer(Modifier.width(12.dp))
                Text(topic.name, color = Color.White, fontWeight = FontWeight.Bold, fontSize = 18.sp)
                Spacer(Modifier.weight(1f))
                CircleIconBtn(Icons.Default.Add, tint = CyanAccent, onClick = {
                    inputVal = ""; inputErr = ""; showAdd = true
                })
            }
            if (stuffs.isEmpty()) {
                Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
                    Text("No stuffs yet — tap + to add one", color = Color.White.copy(alpha = 0.54f))
                }
            } else {
                val hiddenStuffs  = remember { mutableStateListOf<String>() }
                val sDragIndex    = remember { mutableIntStateOf(-1) }
                val sDragOffsetPx = remember { mutableFloatStateOf(0f) }
                val density       = androidx.compose.ui.platform.LocalDensity.current
                val sRealHeightPx = remember { mutableFloatStateOf(0f) }
                val sItemHeightPx = if (sRealHeightPx.floatValue > 0f) sRealHeightPx.floatValue + with(density) { 10.dp.toPx() } else with(density) { 72.dp.toPx() }

                Column(
                    Modifier
                        .fillMaxSize()
                        .verticalScroll(rememberScrollState())
                        .padding(16.dp)
                ) {
                    stuffs.forEachIndexed { idx, stuff ->
                        if (hiddenStuffs.contains(stuff)) return@forEachIndexed
                        key(stuff) {

                        val isDragging = inMoveMode && sDragIndex.intValue == idx
                        val sHoverIdx = if (sDragIndex.intValue >= 0) (sDragIndex.intValue + (sDragOffsetPx.floatValue / sItemHeightPx).toInt()).coerceIn(0, stuffs.size - 1) else -1
                        val sSlideTarget = when {
                            sHoverIdx < 0 || isDragging -> 0f
                            sDragIndex.intValue < idx && idx <= sHoverIdx -> -sItemHeightPx
                            sDragIndex.intValue > idx && idx >= sHoverIdx -> sItemHeightPx
                            else -> 0f
                        }
                        val sSlidePx by androidx.compose.animation.core.animateFloatAsState(sSlideTarget, if (sDragIndex.intValue >= 0) androidx.compose.animation.core.tween(250) else androidx.compose.animation.core.snap(), label = "stuffSlide")

                        

                        var showEraseConfirm by remember { mutableStateOf(false) }
                        if (showEraseConfirm) {
                            AlertDialog(
                                onDismissRequest = { showEraseConfirm = false },
                                containerColor   = Color(0xFF1A1A1A),
                                title = {
                                    HideBarsInDialog()
                                    Text("Erase Stuff?", color = Color.White, fontWeight = FontWeight.Bold)
                                },
                                text  = { Text("Delete \"$stuff\" for good?", color = Color.White.copy(alpha = 0.7f)) },
                                confirmButton = {
                                    TextButton(onClick = {
                                        showEraseConfirm = false
                                        stuffs = stuffs.toMutableList().also { it.removeAt(idx) }
                                        save()
                                    }) { Text("Erase", color = RedAcc, fontWeight = FontWeight.Bold) }
                                },
                                dismissButton = {
                                    TextButton(onClick = { showEraseConfirm = false }) {
                                        Text("Cancel", color = Color.White.copy(alpha = 0.54f))
                                    }
                                }
                            )
                        }

                        

                        if (inMoveMode) {
                            // drag mode: plain Surface with drag gesture, no SwipeToDismissBox
                            Surface(
                                color  = if (isDragging) CyanAccent.copy(alpha = 0.18f) else Color(0xFF1A1A1A),
                                shape  = RoundedCornerShape(12.dp),
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .onSizeChanged { sRealHeightPx.floatValue = it.height.toFloat() }
                                    .pointerInput(idx, sItemHeightPx) {
                                        detectDragGesturesAfterLongPress(
                                            onDragStart = {
                                                sDragIndex.intValue      = idx
                                                sDragOffsetPx.floatValue = 0f
                                            },
                                            onDrag = { _, drag ->
                                                sDragOffsetPx.floatValue += drag.y
                                            },
                                            onDragEnd = {
                                                val to = (sDragIndex.intValue +
                                                    (sDragOffsetPx.floatValue / sItemHeightPx).toInt())
                                                    .coerceIn(0, stuffs.size - 1)
                                                if (to != sDragIndex.intValue) {
                                                    val mut  = stuffs.toMutableList()
                                                    val item = mut.removeAt(sDragIndex.intValue)
                                                    mut.add(to, item)
                                                    stuffs = mut
                                                    save()
                                                }
                                                sDragIndex.intValue      = -1
                                                sDragOffsetPx.floatValue = 0f
                                            },
                                            onDragCancel = {
                                                sDragIndex.intValue      = -1
                                                sDragOffsetPx.floatValue = 0f
                                            }
                                        )
                                    }
                                    .offset { IntOffset(0, if (isDragging) sDragOffsetPx.floatValue.toInt() else sSlidePx.toInt()) }
                            ) {
                                Row(
                                    Modifier.padding(horizontal = 16.dp, vertical = 14.dp),
                                    verticalAlignment = Alignment.CenterVertically
                                ) {
                                    Icon(Icons.Default.DragHandle, null,
                                        tint = CyanAccent.copy(alpha = 0.6f),
                                        modifier = Modifier.size(18.dp))
                                    Spacer(Modifier.width(12.dp))
                                    Text(stuff, color = Color.White, modifier = Modifier.weight(1f))
                                }
                            }
                        } else {
                            // normal mode: SwipeToDismissBox + long press erase
                            val sWidthHolder = remember { floatArrayOf(0f) }
                            val dismissState = rememberSwipeToDismissBoxState(positionalThreshold = { totalDistance ->
                                sWidthHolder[0] = totalDistance
                                totalDistance * 0.6f
                            })
                            LaunchedEffect(dismissState) {
                                snapshotFlow { runCatching { kotlin.math.abs(dismissState.requireOffset()) }.getOrDefault(0f) }
                                    .collect { off -> if (sWidthHolder[0] > 0f && off >= sWidthHolder[0] - 2f) hiddenStuffs.add(stuff) }
                            }
                            SwipeToDismissBox(
                                state = dismissState,
                                backgroundContent = {
                                    Box(Modifier.fillMaxSize()
                                        .background(Color.White.copy(alpha = 0.08f), RoundedCornerShape(12.dp)))
                                }
                            ) {
                                Surface(
                                    color  = Color(0xFF1A1A1A),
                                    shape  = RoundedCornerShape(12.dp),
                                    modifier = Modifier.fillMaxWidth()
                                        .pointerInput(stuff) {
                                            detectTapGestures(onLongPress = { showEraseConfirm = true })
                                        }
                                ) {
                                    Row(
                                        Modifier.padding(horizontal = 16.dp, vertical = 14.dp),
                                        verticalAlignment = Alignment.CenterVertically
                                    ) {
                                        Box(Modifier.size(7.dp).background(CyanAccent, CircleShape))
                                        Spacer(Modifier.width(12.dp))
                                        Text(stuff, color = Color.White, modifier = Modifier.weight(1f))
                                    }
                                }
                            }
                        }

                        
                        Spacer(Modifier.height(10.dp))
                        }
                    }
                }
            }
        }
    }
}

// function:HideBarsInDialog — hides status + nav bars on the dialog's own window so they never pop back. calls: LocalView, DialogWindowProvider, WindowCompat.getInsetsController, hide.
@Composable
fun HideBarsInDialog() {
    val view = LocalView.current
    SideEffect {
        var v: View? = view
        var win: Window? = null
        while (v != null && win == null) {
            if (v is DialogWindowProvider) {
                win = v.window
            }
            v = v.parent as? View
        }
        win?.let {
            val bars = WindowCompat.getInsetsController(it, it.decorView)
            bars.systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            bars.hide(WindowInsetsCompat.Type.systemBars())
        }
    }
}