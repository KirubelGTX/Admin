// Reminders.kt — xml holds only {name, desc}. Every alarm's S_TIME, E_TIME, DATE,
// CHECK lives in /data/admin/alarm/auto and is written by this file on add/remove/
// confirm. alarmd owns all scheduling. Kotlin reacts to "ALARM <name>" (one-shot
// notif+sound) and "HAZARD <name>" (raises dnd/volume, one-shot sound, then
// vibrates continuously until user confirms the pattern).
// "MIDNIGHT" clears hazard state. Broadcast to alarmd = "REFRESH".

package device.admin

import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.os.Build
import androidx.core.app.NotificationCompat


import org.w3c.dom.Element
import java.io.File
import java.text.SimpleDateFormat
import java.util.*
import javax.xml.parsers.DocumentBuilderFactory
import javax.xml.transform.OutputKeys
import javax.xml.transform.TransformerFactory
import javax.xml.transform.dom.DOMSource
import javax.xml.transform.stream.StreamResult

// const:REMINDERS_PATH — disk path where reminders are persisted across reboots.
private const val REMINDERS_PATH = "/data/admin/Configurations/Main/reminders.xml"
// const:AUTO_PATH — alarmd's auto file, one human time per line.
private const val AUTO_PATH = "/data/admin/alarm/auto"
// const:CHANNEL_ID — notification channel id for reminder notifications.
private const val CHANNEL_ID = "admin_reminders"

// data class:ReminderEntry — xml fields only; times/date live in auto file. multiple/group/count tag group-reminders (name_1, name_2...).
data class ReminderEntry(
    val name: String,
    val desc: String,
    val sTime: String,
    val eTime: String,
    val date: String,
    val multiple: Boolean = false,
    val group: String = "",
    val count: Int = 0
)

// object:Reminders — singleton. seeds alarmd, reacts to fires, persists.
object Reminders {

    private val reminders = java.util.concurrent.CopyOnWriteArrayList<ReminderEntry>()
    private lateinit var appContext: Context
    @Volatile private var alarmdConnected: Boolean = false

    // hazard state — active names + saved dnd/volume + vibrator, all under hazardLock. 🔒
    private val hazardLock = Any()
    private val activeHazards = mutableSetOf<String>()
    private var hazardPending = false
    private var savedDndFilter = -1
    private var savedNotifVol = -1
    private var savedRingVol = -1
    private var savedAlarmVol = -1
    private var hazardAudioManager: android.media.AudioManager? = null
    private var hazardVibrator: android.os.Vibrator? = null

    // function:init — called from EngineBrain. creates channel, loads xml,
    // starts the alarmd bridge + listener, seeds every un-done reminder, wires
    // MethodChannel for Dart. calls: createChannel, loadFromDisk, startBridge,
    // seedReminder, MethodChannel.setMethodCallHandler.
    // function:init — called from EngineBrain. creates channel, loads xml, starts bridge. calls: createChannel, loadFromDisk, startBridge.
    fun init(context: Context) {
        appContext = context.applicationContext
        createChannel()
        loadFromDisk()
        startBridge()
    }

    // function:getAll — returns full reminder list merged with auto file data. calls: readAutoFile.
    fun getAll(): List<Map<String, String>> {
        val autoByName = readAutoFile().associateBy { it["NAME"] ?: "" }
        return reminders.map { r ->
            val a = autoByName[r.name]
            mapOf(
                "name"     to r.name,
                "desc"     to r.desc,
                "sTime"    to (a?.get("S_TIME") ?: ""),
                "eTime"    to (a?.get("E_TIME") ?: ""),
                "date"     to (a?.get("DATE")   ?: ""),
                "checked"  to (a?.get("CHECK")  ?: "false"),
                "multiple" to r.multiple.toString(),
                "group"    to r.group,
                "count"    to r.count.toString()
            )
        }
    }

    // function:reload — reloads from disk, sends refresh, returns fresh list. calls: loadFromDisk, sendRefresh, getAll.
    fun reload(): List<Map<String, String>> {
        loadFromDisk()
        sendRefresh()
        return getAll()
    }

    // function:add — validates + pattern-records + persists a new reminder, fires onResult(true/false). calls: ReminderSocketBridge, Shell.cmd, saveToDisk, appendAutoLine, sendRefresh.
    fun add(name: String, desc: String, sTime: String, eTime: String, date: String, onResult: (Boolean, String) -> Unit) {
        if (name.isEmpty() || !name.all { it.isLetterOrDigit() || it == ' ' }) { onResult(false, "name invalid"); return }
        if (reminders.any { it.name == name || it.group == name }) { onResult(false, "name already exists"); return }
        if (date.isEmpty() || sTime.isEmpty() || eTime.isEmpty()) { onResult(false, "time/date empty"); return }
        val sMin = humanToMinute(sTime)
        val eMin = humanToMinute(eTime)
        if (sMin == null || eMin == null || sMin >= eMin) { onResult(false, "bad time range"); return }
        if (!alarmdConnected) { onResult(false, "alarmd not connected"); return }
        val uimdOk = Shell.cmd("test -S /data/admin/UIMD/command && echo yes")
            .exec().out.any { it.trim() == "yes" }
        if (!uimdOk) { onResult(false, "UIMD dead"); return }
        File("/data/admin/Secure").mkdirs()
        val txtPath  = "/data/admin/Secure/$name.txt"
        val sockPath = "/data/admin/Secure/$name"
        ReminderSocketBridge.startListening(sockPath) { patternResult ->
            android.os.Handler(android.os.Looper.getMainLooper()).post {
                if (patternResult == "PATTERN_REC_SS") {
                    val entry = ReminderEntry(name, desc, sTime, eTime, date)
                    reminders.add(entry)
                    saveToDisk()
                    appendAutoLine(buildAutoLine(sTime, eTime, date, "false", name))
                    sendRefresh()
                    onResult(true, "")
                } else { onResult(false, "pattern not recorded") }
            }
        }
        Thread {
            var tries = 0
            while (!File(sockPath).exists() && tries < 200) { Thread.sleep(10); tries++ }
            Shell.cmd("echo \"run PatternScreen.so record $txtPath $sockPath\" | nc -U /data/admin/UIMD/command").exec()
        }.start()
    }

    // function:addMultiple — validates + pattern-records ONCE (shared) + persists N sub-reminders base_1..base_N, fires onResult(true/false). calls: ReminderSocketBridge, Shell.cmd, saveToDisk, appendAutoLine, sendRefresh.
    fun addMultiple(baseName: String, desc: String, times: List<Triple<String, String, String>>, onResult: (Boolean, String) -> Unit) {
        if (baseName.isEmpty() || !baseName.all { it.isLetterOrDigit() || it == ' ' }) { onResult(false, "name invalid"); return }
        if (reminders.any { it.name == baseName || it.group == baseName }) { onResult(false, "name already exists"); return }
        if (times.isEmpty()) { onResult(false, "no times given"); return }
        for ((sTime, eTime, date) in times) {
            if (date.isEmpty() || sTime.isEmpty() || eTime.isEmpty()) { onResult(false, "time/date empty"); return }
            val sMin = humanToMinute(sTime)
            val eMin = humanToMinute(eTime)
            if (sMin == null || eMin == null || sMin >= eMin) { onResult(false, "bad time range"); return }
        }
        if (!alarmdConnected) { onResult(false, "alarmd not connected"); return }
        val uimdOk = Shell.cmd("test -S /data/admin/UIMD/command && echo yes")
            .exec().out.any { it.trim() == "yes" }
        if (!uimdOk) { onResult(false, "UIMD dead"); return }
        File("/data/admin/Secure").mkdirs()
        val txtPath  = "/data/admin/Secure/$baseName.txt"
        val sockPath = "/data/admin/Secure/$baseName"
        ReminderSocketBridge.startListening(sockPath) { patternResult ->
            android.os.Handler(android.os.Looper.getMainLooper()).post {
                if (patternResult == "PATTERN_REC_SS") {
                    val count = times.size
                    times.forEachIndexed { i, t ->
                        val (sTime, eTime, date) = t
                        val subName = "${baseName}_${i + 1}"
                        val entry = ReminderEntry(subName, desc, sTime, eTime, date, multiple = true, group = baseName, count = count)
                        reminders.add(entry)
                        appendAutoLine(buildAutoLine(sTime, eTime, date, "false", subName))
                    }
                    saveToDisk()
                    sendRefresh()
                    onResult(true, "")
                } else { onResult(false, "pattern not recorded") }
            }
        }
        Thread {
            var tries = 0
            while (!File(sockPath).exists() && tries < 200) { Thread.sleep(10); tries++ }
            Shell.cmd("echo \"run PatternScreen.so record $txtPath $sockPath\" | nc -U /data/admin/UIMD/command").exec()
        }.start()
    }

    // function:update — validates + persists updated reminder fields, returns true on success. calls: readAutoFile, saveToDisk, removeAutoLineByName, appendAutoLine, sendRefresh.
    fun update(oldName: String, newName: String, desc: String, sTime: String, eTime: String, date: String): Pair<Boolean, String> {
        if (oldName.isEmpty() || newName.isEmpty()) return false to "name empty"
        if (!newName.all { it.isLetterOrDigit() || it == ' ' }) return false to "name invalid"
        if (newName != oldName && reminders.any { it.name == newName }) return false to "name already exists"
        if (date.isEmpty() || sTime.isEmpty() || eTime.isEmpty()) return false to "time/date empty"
        val sMin = humanToMinute(sTime)
        val eMin = humanToMinute(eTime)
        if (sMin == null || eMin == null || sMin >= eMin) return false to "bad time range"
        val idx = reminders.indexOfFirst { it.name == oldName }
        if (idx < 0) return false to "not found"
        val autoByName = readAutoFile().associateBy { it["NAME"] ?: "" }
        val oldCheck   = autoByName[oldName]?.get("CHECK") ?: "false"
        if (newName != oldName) {
            val oldTxt = File("/data/admin/Secure/$oldName.txt")
            val newTxt = File("/data/admin/Secure/$newName.txt")
            if (oldTxt.exists()) oldTxt.renameTo(newTxt)
            val oldSock = File("/data/admin/Secure/$oldName")
            if (oldSock.exists()) oldSock.delete()
        }
        reminders[idx] = ReminderEntry(newName, desc, sTime, eTime, date)
        saveToDisk()
        removeAutoLineByName(oldName)
        appendAutoLine(buildAutoLine(sTime, eTime, date, oldCheck, newName))
        sendRefresh()
        return true to ""
    }

    // function:updateGroup — rewrites a multiple-group: rename base, update desc, add/remove slots, rewrite auto lines. Pattern file stays one-per-group. returns (ok, reason). calls: readAutoFile, removeAutoLineByName, appendAutoLine, saveToDisk, sendRefresh.
    fun updateGroup(oldGroup: String, newGroup: String, desc: String, times: List<Triple<String, String, String>>): Pair<Boolean, String> {
        if (oldGroup.isEmpty() || newGroup.isEmpty()) return false to "name empty"
        if (!newGroup.all { it.isLetterOrDigit() || it == ' ' }) return false to "name invalid"
        if (newGroup != oldGroup && reminders.any { it.name == newGroup || it.group == newGroup }) return false to "name already exists"
        if (times.isEmpty()) return false to "no times given"
        if (times.size > 10) return false to "max 10 slots"
        for ((sTime, eTime, date) in times) {
            if (date.isEmpty() || sTime.isEmpty() || eTime.isEmpty()) return false to "time/date empty"
            val sMin = humanToMinute(sTime); val eMin = humanToMinute(eTime)
            if (sMin == null || eMin == null || sMin >= eMin) return false to "bad time range"
        }
        val members = reminders.filter { it.group == oldGroup }
        if (members.isEmpty()) return false to "not found"
        val autoByName = readAutoFile().associateBy { it["NAME"] ?: "" }
        val oldChecks = members.sortedBy { it.name.substringAfterLast("_").toIntOrNull() ?: 0 }
            .map { autoByName[it.name]?.get("CHECK") ?: "false" }
        if (newGroup != oldGroup) {
            val oldTxt = File("/data/admin/Secure/$oldGroup.txt")
            val newTxt = File("/data/admin/Secure/$newGroup.txt")
            if (oldTxt.exists()) oldTxt.renameTo(newTxt)
            val oldSock = File("/data/admin/Secure/$oldGroup")
            if (oldSock.exists()) oldSock.delete()
        }
        members.forEach { removeAutoLineByName(it.name) }
        reminders.removeAll { it.group == oldGroup }
        times.forEachIndexed { i, t ->
            val (sTime, eTime, date) = t
            val subName = "${newGroup}_${i + 1}"
            val check   = oldChecks.getOrElse(i) { "false" }
            val entry = ReminderEntry(subName, desc, sTime, eTime, date, multiple = true, group = newGroup, count = times.size)
            reminders.add(entry)
            appendAutoLine(buildAutoLine(sTime, eTime, date, check, subName))
        }
        saveToDisk()
        sendRefresh()
        return true to ""
    }

    // function:authFinish — pattern-gates reminder finish, fires onResult("success"/"failed"/"uimd_dead"/"not_found"). calls: ReminderSocketBridge, Shell.cmd, updateCheckByName, sendRefresh, removeHazard.
    fun authFinish(name: String, onResult: (String) -> Unit) {
        if (name.isEmpty()) { onResult("not_found"); return }
        val idx = reminders.indexOfFirst { it.name == name }
        if (idx < 0) { onResult("not_found"); return }
        val r = reminders[idx]
        val patternKey = if (r.multiple) r.group else name
        File("/data/admin/Secure").mkdirs()
        val txtPath  = "/data/admin/Secure/$patternKey.txt"
        val sockPath = "/data/admin/Secure/$patternKey"
        if (!File(txtPath).exists()) {
            postNoSecurityNotification(name)
            updateCheckByName(name, "true")
            sendRefresh()
            removeHazard(name)
            onResult("success")
            return
        }
        val uimdOk = Shell.cmd("test -S /data/admin/UIMD/command && echo yes")
            .exec().out.any { it.trim() == "yes" }
        if (!uimdOk) { onResult("uimd_dead"); return }
        ReminderSocketBridge.startListening(sockPath) { patternResult ->
            android.os.Handler(android.os.Looper.getMainLooper()).post {
                if (patternResult == "PATTERN_MATCH") {
                    updateCheckByName(name, "true")
                    sendRefresh()
                    removeHazard(name)
                    onResult("success")
                } else { onResult("failed") }
            }
        }
        Thread {
            var tries = 0
            while (!File(sockPath).exists() && tries < 200) { Thread.sleep(10); tries++ }
            Shell.cmd("echo \"run PatternScreen.so auth slight $txtPath $sockPath\" | nc -U /data/admin/UIMD/command").exec()
        }.start()
    }

    // function:authErase — pattern-gates reminder erase, fires onResult("success"/"failed"/"uimd_dead"/"not_found"). calls: ReminderSocketBridge, Shell.cmd, removeAutoLineByName, saveToDisk, sendRefresh.
    fun authErase(name: String, onResult: (String) -> Unit) {
        if (name.isEmpty()) { onResult("not_found"); return }
        val idx = reminders.indexOfFirst { it.name == name }
        if (idx < 0) { onResult("not_found"); return }
        val r = reminders[idx]
        val patternKey = if (r.multiple) r.group else name
        File("/data/admin/Secure").mkdirs()
        val txtPath  = "/data/admin/Secure/$patternKey.txt"
        val sockPath = "/data/admin/Secure/$patternKey"
        if (!File(txtPath).exists()) {
            postNoSecurityNotification(name)
            removeAutoLineByName(name)
            reminders.removeAt(idx)
            saveToDisk()
            sendRefresh()
            onResult("success")
            return
        }
        val uimdOk = Shell.cmd("test -S /data/admin/UIMD/command && echo yes")
            .exec().out.any { it.trim() == "yes" }
        if (!uimdOk) { onResult("uimd_dead"); return }
        ReminderSocketBridge.startListening(sockPath) { patternResult ->
            android.os.Handler(android.os.Looper.getMainLooper()).post {
                if (patternResult == "PATTERN_MATCH") {
                    removeAutoLineByName(name)
                    reminders.removeAt(idx)
                    saveToDisk()
                    sendRefresh()
                    onResult("success")
                } else { onResult("failed") }
            }
        }
        Thread {
            var tries = 0
            while (!File(sockPath).exists() && tries < 200) { Thread.sleep(10); tries++ }
            Shell.cmd("echo \"run PatternScreen.so auth slight $txtPath $sockPath\" | nc -U /data/admin/UIMD/command").exec()
        }.start()
    }

    // function:authEraseGroup — pattern-gates once on the group's shared pattern, then erases every sub-reminder + auto-line in the group, fires onResult("success"/"failed"/"uimd_dead"/"not_found"). calls: ReminderSocketBridge, Shell.cmd, removeAutoLineByName, saveToDisk, sendRefresh.
    fun authEraseGroup(group: String, onResult: (String) -> Unit) {
        if (group.isEmpty()) { onResult("not_found"); return }
        val members = reminders.filter { it.group == group }
        if (members.isEmpty()) { onResult("not_found"); return }
        File("/data/admin/Secure").mkdirs()
        val txtPath  = "/data/admin/Secure/$group.txt"
        val sockPath = "/data/admin/Secure/$group"
        if (!File(txtPath).exists()) {
            members.forEach { postNoSecurityNotification(it.name); removeAutoLineByName(it.name) }
            reminders.removeAll(members)
            saveToDisk()
            sendRefresh()
            onResult("success")
            return
        }
        val uimdOk = Shell.cmd("test -S /data/admin/UIMD/command && echo yes")
            .exec().out.any { it.trim() == "yes" }
        if (!uimdOk) { onResult("uimd_dead"); return }
        ReminderSocketBridge.startListening(sockPath) { patternResult ->
            android.os.Handler(android.os.Looper.getMainLooper()).post {
                if (patternResult == "PATTERN_MATCH") {
                    members.forEach { removeAutoLineByName(it.name) }
                    reminders.removeAll(members)
                    saveToDisk()
                    sendRefresh()
                    onResult("success")
                } else { onResult("failed") }
            }
        }
        Thread {
            var tries = 0
            while (!File(sockPath).exists() && tries < 200) { Thread.sleep(10); tries++ }
            Shell.cmd("echo \"run PatternScreen.so auth slight $txtPath $sockPath\" | nc -U /data/admin/UIMD/command").exec()
        }.start()
    }

    // function:authOnly — pattern-gates auth only (no state change), fires onResult("success"/"failed"/"uimd_dead"/"not_found"/"no_security"). calls: ReminderSocketBridge, Shell.cmd.
    fun authOnly(name: String, onResult: (String) -> Unit) {
        if (name.isEmpty()) { onResult("not_found"); return }
        val r0 = reminders.firstOrNull { it.name == name } ?: run { onResult("not_found"); return }
        val patternKey = if (r0.multiple) r0.group else name
        File("/data/admin/Secure").mkdirs()
        val txtPath  = "/data/admin/Secure/$patternKey.txt"
        val sockPath = "/data/admin/Secure/$patternKey"
        if (!File(txtPath).exists()) { onResult("no_security"); return }
        val uimdOk = Shell.cmd("test -S /data/admin/UIMD/command && echo yes")
            .exec().out.any { it.trim() == "yes" }
        if (!uimdOk) { onResult("uimd_dead"); return }
        ReminderSocketBridge.startListening(sockPath) { patternResult ->
            android.os.Handler(android.os.Looper.getMainLooper()).post {
                if (patternResult == "PATTERN_MATCH") onResult("success")
                else onResult("failed")
            }
        }
        Thread {
            var tries = 0
            while (!File(sockPath).exists() && tries < 200) { Thread.sleep(10); tries++ }
            Shell.cmd("echo \"run PatternScreen.so auth slight $txtPath $sockPath\" | nc -U /data/admin/UIMD/command").exec()
        }.start()
    }

    // function:startBridge — boots AlarmSocketBridge, registers TIMER listener
    // and connection listener. on (re)connect re-seeds every un-done reminder.
    // on disconnect posts an "alarmd has been killed" notification.
    // calls: AlarmSocketBridge.start/addListener/addConnectionListener,
    // seedReminder, notifyAlarmdDead.
    private fun startBridge() {
        AlarmSocketBridge.start()
        AlarmSocketBridge.addListener { line -> onAlarmSignal(line) }
        AlarmSocketBridge.addConnectionListener { connected ->
            alarmdConnected = connected
            if (connected) sendRefresh() else notifyAlarmdDead()
        }
    }

    // function:extractQuoted — pulls KEY="VALUE" from a line. calls: nothing.
    private fun extractQuoted(line: String, key: String): String? {
        val needle = "$key=\""
        val p = line.indexOf(needle)
        if (p < 0) return null
        val start = p + needle.length
        val end = line.indexOf('"', start)
        if (end < 0) return null
        return line.substring(start, end)
    }

    // function:parseAutoLine — "KEY=\"VALUE\"..." → map of key→value. calls: extractQuoted.
    private fun parseAutoLine(line: String): Map<String, String>? {
        val keys = listOf("S_TIME", "E_TIME", "DATE", "CHECK", "NAME")
        val out = mutableMapOf<String, String>()
        for (k in keys) {
            val v = extractQuoted(line, k) ?: return null
            out[k] = v
        }
        return out
    }

    // function:readAutoFile — returns every auto file line as a parsed map. calls: File.readLines, parseAutoLine.
    private fun readAutoFile(): List<Map<String, String>> {
        val f = File(AUTO_PATH)
        if (!f.exists()) return emptyList()
        val out = mutableListOf<Map<String, String>>()
        for (line in f.readLines()) {
            if (line.isBlank()) continue
            val m = parseAutoLine(line) ?: continue
            out.add(m)
        }
        return out
    }

    // function:buildAutoLine — assembles one auto file line from fields. calls: nothing.
    private fun buildAutoLine(sTime: String, eTime: String, date: String, check: String, name: String): String =
        "S_TIME=\"$sTime\" E_TIME=\"$eTime\" DATE=\"$date\" CHECK=\"$check\" NAME=\"$name\""

    // function:appendAutoLine — appends one line to auto file. calls: File.appendText.
    private fun appendAutoLine(line: String) {
        val f = File(AUTO_PATH)
        f.parentFile?.mkdirs()
        f.appendText(line + "\n")
    }

    // function:removeAutoLineByName — drops every auto line whose NAME matches. calls: File.readLines, File.writeText, extractQuoted.
    private fun removeAutoLineByName(name: String) {
        val f = File(AUTO_PATH)
        if (!f.exists()) return
        val kept = f.readLines().filter { line ->
            if (line.isBlank()) false
            else extractQuoted(line, "NAME") != name
        }
        f.writeText(kept.joinToString("\n") + if (kept.isNotEmpty()) "\n" else "")
    }

    // function:updateCheckByName — rewrites CHECK field for one alarm's line. calls: File.readLines, File.writeText, extractQuoted.
    private fun updateCheckByName(name: String, newCheck: String) {
        val f = File(AUTO_PATH)
        if (!f.exists()) return
        val out = mutableListOf<String>()
        for (line in f.readLines()) {
            if (line.isBlank()) continue
            if (extractQuoted(line, "NAME") == name) {
                out.add(Regex("CHECK=\"[^\"]*\"").replace(line, "CHECK=\"$newCheck\""))
            } else {
                out.add(line)
            }
        }
        f.writeText(out.joinToString("\n") + if (out.isNotEmpty()) "\n" else "")
    }

    // function:humanToMinute — "HH:MM:SS:MS:AM|PM" → minutes since midnight, null on bad input. calls: nothing.
    private fun humanToMinute(s: String): Int? {
        val parts = s.split(":")
        if (parts.size != 5) return null
        val hh = parts[0].toIntOrNull() ?: return null
        val mm = parts[1].toIntOrNull() ?: return null
        val ampm = parts[4].uppercase()
        if (hh !in 1..12 || mm !in 0..59) return null
        if (ampm != "AM" && ampm != "PM") return null
        val h24 = when {
            ampm == "PM" && hh != 12 -> hh + 12
            ampm == "PM" && hh == 12 -> 12
            ampm == "AM" && hh == 12 -> 0
            else -> hh
        }
        return h24 * 60 + mm
    }

    // function:displayName — strips trailing "_N" from group sub-names so notifications show the group base. calls: nothing.
    private fun displayName(name: String): String {
        val idx = name.lastIndexOf('_')
        if (idx <= 0) return name
        val tail = name.substring(idx + 1)
        return if (tail.isNotEmpty() && tail.all { it.isDigit() }) name.substring(0, idx) else name
    }

    // function:sendRefresh — sends REFRESH to alarmd over the persistent socket. calls: AlarmSocketBridge.send.
    private fun sendRefresh() {
        Thread { AlarmSocketBridge.send("REFRESH") }.start()
    }

    // function:postNoSecurityNotification — posts "allowed without security check" for a missing pattern file. calls: NotificationCompat.Builder, NotificationManager.notify, NotificationSoundPlayer.play.
    private fun postNoSecurityNotification(name: String) {
        val nm = appContext.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        val notif = NotificationCompat.Builder(appContext, CHANNEL_ID)
            .setSmallIcon(android.R.drawable.ic_dialog_alert)
            .setContentTitle("Security check bypassed")
            .setContentText("$name — allowed without security check (pattern file missing)")
            .setAutoCancel(true)
            .setPriority(NotificationCompat.PRIORITY_HIGH)
            .build()
        NotificationSoundPlayer.play(appContext)
        nm.notify(777777, notif)
    }

    // function:notifyAlarmdDead — posts "alarmd has been killed" notification.
    // calls: NotificationCompat.Builder, NotificationManager.notify, NotificationSoundPlayer.play.
    private fun notifyAlarmdDead() {
        val nm = appContext.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        val notif = NotificationCompat.Builder(appContext, CHANNEL_ID)
            .setSmallIcon(android.R.drawable.ic_popup_reminder)
            .setContentTitle("alarmd has been killed")
            .setContentText("reminders paused — reconnecting")
            .setAutoCancel(true)
            .setPriority(NotificationCompat.PRIORITY_HIGH)
            .build()
        NotificationSoundPlayer.play(appContext)
        nm.notify(888888, notif)
    }

    // function:onAlarmSignal — handles ALARM/HAZARD/MIDNIGHT from alarmd. calls: postReminderNotification, addHazard, clearHazardState.
    private fun onAlarmSignal(line: String) {
        if (line == "MIDNIGHT") { clearHazardState(); return }
        if (line.startsWith("ALARM ")) {
            val name = line.removePrefix("ALARM ").trim()
            val r = reminders.firstOrNull { it.name == name } ?: return
            postReminderNotification(r)
            return
        }
        if (line.startsWith("HAZARD ")) {
            val name = line.removePrefix("HAZARD ").trim()
            if (name.isEmpty()) return
            val r = reminders.firstOrNull { it.name == name }
            if (r != null) postReminderNotification(r)
            addHazard(name)
        }
    }



    // function:addHazard — adds name to activeHazards; on first, raises dnd/volume + fires one-shot sound. calls: ensureHazardAlert.
    private fun addHazard(name: String) {
        synchronized(hazardLock) {
            if (activeHazards.contains(name)) return
            val wasEmpty = activeHazards.isEmpty()
            activeHazards.add(name)
            if (wasEmpty) {
                ensureHazardAlert()
            }
        }
    }

    // function:removeHazard — removes name; if now empty, stops vibration (sound already done by then). calls: stopHazardVibration.
    private fun removeHazard(name: String) {
        synchronized(hazardLock) {
            activeHazards.remove(name)
            if (activeHazards.isEmpty()) {
                stopHazardVibration()
            }
        }
    }

    // function:clearHazardState — wipes activeHazards + restores dnd/volume + stops vibration (midnight defensive). calls: restoreHazardAudio, stopHazardVibration.
    private fun clearHazardState() {
        synchronized(hazardLock) { activeHazards.clear() }
        restoreHazardAudio()
        stopHazardVibration()
    }

    // function:ensureHazardAlert — saves dnd+volume, disables dnd, raises ring/alarm/notif, plays one random sound once. calls: SoundEngineBridge.play.
    private fun ensureHazardAlert() {
        if (hazardPending) return
        hazardPending = true
        Thread {
            try {
                val soundList = File("/data/admin/Sounds")
                    .listFiles { f -> f.name.endsWith(".mp3") }?.toList() ?: emptyList()
                if (soundList.isEmpty()) { hazardPending = false; return@Thread }
                val pickFile = soundList.random()
                val am = appContext.getSystemService(android.content.Context.AUDIO_SERVICE) as android.media.AudioManager
                val nm = appContext.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
                savedDndFilter = nm.currentInterruptionFilter
                savedNotifVol  = am.getStreamVolume(android.media.AudioManager.STREAM_NOTIFICATION)
                savedRingVol   = am.getStreamVolume(android.media.AudioManager.STREAM_RING)
                savedAlarmVol  = am.getStreamVolume(android.media.AudioManager.STREAM_ALARM)
                hazardAudioManager = am
                try { nm.setInterruptionFilter(NotificationManager.INTERRUPTION_FILTER_ALL) } catch (_: Exception) {}
                am.setStreamVolume(android.media.AudioManager.STREAM_NOTIFICATION, am.getStreamMaxVolume(android.media.AudioManager.STREAM_NOTIFICATION), 0)
                am.setStreamVolume(android.media.AudioManager.STREAM_RING, am.getStreamMaxVolume(android.media.AudioManager.STREAM_RING), 0)
                am.setStreamVolume(android.media.AudioManager.STREAM_ALARM, am.getStreamMaxVolume(android.media.AudioManager.STREAM_ALARM), 0)
                SoundEngineBridge.onFinished = {
                    restoreHazardAudio()
                    startHazardVibration()
                    hazardPending = false
                }
                SoundEngineBridge.play(pickFile.absolutePath, false)
            } catch (_: Throwable) { hazardPending = false }
        }.start()
    }

    // function:restoreHazardAudio — restores saved dnd filter + ring/alarm/notif volume. calls: nothing.
    private fun restoreHazardAudio() {
        val am = hazardAudioManager ?: return
        if (savedNotifVol >= 0) am.setStreamVolume(android.media.AudioManager.STREAM_NOTIFICATION, savedNotifVol, 0)
        if (savedRingVol  >= 0) am.setStreamVolume(android.media.AudioManager.STREAM_RING, savedRingVol, 0)
        if (savedAlarmVol >= 0) am.setStreamVolume(android.media.AudioManager.STREAM_ALARM, savedAlarmVol, 0)
        if (savedDndFilter >= 0) {
            try {
                val nm = appContext.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
                nm.setInterruptionFilter(savedDndFilter)
            } catch (_: Exception) {}
        }
        savedNotifVol = -1
        savedRingVol = -1
        savedAlarmVol = -1
        savedDndFilter = -1
        hazardAudioManager = null
    }

    // function:startHazardVibration — vibrates continuously until stopHazardVibration cancels it. calls: Vibrator.vibrate.
    private fun startHazardVibration() {
        val vib = appContext.getSystemService(Context.VIBRATOR_SERVICE) as android.os.Vibrator
        hazardVibrator = vib
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            vib.vibrate(android.os.VibrationEffect.createWaveform(longArrayOf(500, 500), 0))
        } else {
            @Suppress("DEPRECATION")
            vib.vibrate(longArrayOf(0, 500, 500), 0)
        }
    }

    // function:stopHazardVibration — cancels the continuous vibration. calls: Vibrator.cancel.
    private fun stopHazardVibration() {
        hazardVibrator?.cancel()
        hazardVibrator = null
    }



    // function:postReminderNotification — posts "name" notification with a tap
    // PendingIntent to ReminderClickReceiver. calls: NotificationCompat.Builder,
    // NotificationManager.notify, NotificationSoundPlayer.play.
    private fun postReminderNotification(r: ReminderEntry) {
        val nm = appContext.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        val clickIntent = Intent(appContext, ReminderClickReceiver::class.java).apply {
            putExtra("name", r.name)
        }
        val clickPi = PendingIntent.getBroadcast(
            appContext, r.name.hashCode(), clickIntent,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        )
        val notif = NotificationCompat.Builder(appContext, CHANNEL_ID)
            .setSmallIcon(android.R.drawable.ic_popup_reminder)
            .setContentTitle(displayName(r.name))
            .setContentIntent(clickPi)
            .setAutoCancel(true)
            .setPriority(NotificationCompat.PRIORITY_HIGH)
            .build()
        NotificationSoundPlayer.play(appContext)
        val uniqueId = r.name.hashCode() + (System.currentTimeMillis() % 1_000_000).toInt()
        nm.notify(uniqueId, notif)
    }

    // function:createChannel — creates the notification channel for Android O+. calls: NotificationManager.createNotificationChannel.
    private fun createChannel() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val ch = NotificationChannel(CHANNEL_ID, "Reminders", NotificationManager.IMPORTANCE_HIGH)
            val nm = appContext.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
            nm.createNotificationChannel(ch)
        }
    }

    // function:loadFromDisk — reads xml into reminders list. calls: DocumentBuilderFactory.
    private fun loadFromDisk() {
        reminders.clear()
        val file = File(REMINDERS_PATH)
        if (!file.exists()) return
        try {
            val doc = DocumentBuilderFactory.newInstance().newDocumentBuilder().parse(file)
            val nodes = doc.getElementsByTagName("reminder")
            for (i in 0 until nodes.length) {
                val el = nodes.item(i) as Element
                fun tag(t: String) = el.getElementsByTagName(t).item(0)?.textContent ?: ""
                reminders.add(ReminderEntry(
                    name = tag("name"),
                    desc = tag("desc"),
                    sTime = "",
                    eTime = "",
                    date = "",
                    multiple = tag("multiple") == "true",
                    group = tag("group"),
                    count = tag("count").toIntOrNull() ?: 0
                ))
            }
        } catch (_: Exception) {}
    }

    // function:saveToDisk — writes full list to xml. calls: TransformerFactory.
    private fun saveToDisk() {
        try {
            File(REMINDERS_PATH).parentFile?.mkdirs()
            val doc = DocumentBuilderFactory.newInstance().newDocumentBuilder().newDocument()
            val root = doc.createElement("reminders")
            doc.appendChild(root)
            for (r in reminders) {
                val el = doc.createElement("reminder")
                fun add(tag: String, value: String) {
                    val node = doc.createElement(tag)
                    node.textContent = value
                    el.appendChild(node)
                }
                add("name", r.name)
                add("desc", r.desc)
                add("multiple", r.multiple.toString())
                add("group", r.group)
                add("count", r.count.toString())
                root.appendChild(el)
            }
            val transformer = TransformerFactory.newInstance().newTransformer()
            transformer.setOutputProperty(OutputKeys.INDENT, "yes")
            transformer.transform(DOMSource(doc), StreamResult(File(REMINDERS_PATH)))
        } catch (_: Exception) {}
    }




}

// class:ReminderClickReceiver — fires when user taps a reminder notification.
// posts a single "clicked" notification.
class ReminderClickReceiver : BroadcastReceiver() {

    // function:onReceive — posts a "clicked" notification when user taps the reminder.
    // calls: NotificationCompat.Builder, NotificationManager.notify, NotificationSoundPlayer.play.
    override fun onReceive(context: Context, intent: Intent) {
        android.util.Log.d("ReminderClick", "🔔 ReminderClickReceiver FIRED")
        val name = intent.getStringExtra("name") ?: ""
        val nm = context.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        val notif = NotificationCompat.Builder(context, CHANNEL_ID)
            .setSmallIcon(android.R.drawable.ic_popup_reminder)
            .setContentTitle("clicked")
            .setContentText(if (name.isNotEmpty()) name.substringBeforeLast('_', name) else name)
            .setAutoCancel(true)
            .setPriority(NotificationCompat.PRIORITY_HIGH)
            .build()
        NotificationSoundPlayer.play(context)
        nm.notify(999999, notif)
    }
}