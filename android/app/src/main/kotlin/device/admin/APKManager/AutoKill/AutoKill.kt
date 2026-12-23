package device.admin

import android.content.Context
import java.io.File

// AutoKill.kt — per-app auto-kill timers (seconds).
// Owns its disk file, RAM map, load, save, set, remove and fire.
// Focus.kt fires/pauses the counter on focus/blur.
object AutoKill {
    // file — disk path where auto-kill timers persist 💾
    private val file = File("/data/admin/Configurations/Main/autokill.list")

    // map — RAM copy: packageName -> auto-kill delay in seconds 🐏
    internal val map = java.util.concurrent.ConcurrentHashMap<String, Int>()

    // activeCounters — pkgs with a live native counter (started, maybe paused) 🐏
    private val activeCounters = java.util.concurrent.ConcurrentHashMap.newKeySet<String>()

    // function:load — reads file into map at init(), registers the onKilled listener. calls: File.readLines, LogStore.push, AutoKillHelperBridge.addListener, AutoKillNotif.hide.
    internal fun load() {
        if (file.exists()) {
            for (line in file.readLines()) {
                val trimmed = line.trim()
                if (trimmed.isEmpty() || !trimmed.contains(":")) continue
                val pkg = trimmed.substringBefore(":")
                val secs = trimmed.substringAfter(":").trim().toIntOrNull() ?: continue
                if (pkg.isNotEmpty()) map[pkg] = secs
            }
        }
        AutoKillHelperBridge.addListener { pkg ->
            activeCounters.remove(pkg)
            APKManager.appContext?.let { AutoKillNotif.hide(it, pkg, "killed") }
        }
        LogStore.push("APKManager: loaded autoKill (${map.size} entries)")
    }

    // function:save — rewrites the whole file from map. calls: File.writeText.
    private fun save() {
        file.parentFile?.mkdirs()
        val lines = map.entries.map { "${it.key}:${it.value}" }
        file.writeText(lines.joinToString("\n") + if (lines.isNotEmpty()) "\n" else "")
    }

    // function:set — sets the delay for a pkg, refuses 5s or under. calls: save, LogStore.push.
    fun set(packageName: String, seconds: Int) {
        if (seconds <= 5) {
            LogStore.push("APKManager: refusing autoKill $seconds s for $packageName (5s minimum)")
            return
        }
        map[packageName] = seconds
        save()
        LogStore.push("APKManager: set autoKill $seconds s for $packageName")
    }

    // function:remove — clears the delay for a pkg, saves, cancels any live counter + notif. calls: save, LogStore.push, AutoKillHelperBridge.cancel, AutoKillNotif.hide.
    fun remove(packageName: String) {
        if (map.remove(packageName) != null) {
            save()
            AutoKillHelperBridge.cancel(packageName)
            activeCounters.remove(packageName)
            APKManager.appContext?.let { AutoKillNotif.hide(it, packageName, "removed") }
            LogStore.push("APKManager: removed autoKill for $packageName")
        }
    }

    // function:fireIfSet — if pkg has a timer, resumes an existing counter or vibrates+starts a fresh one, shows notif either way. calls: Vibrator.vibrate, AutoKillHelperBridge.start, AutoKillHelperBridge.resume, AutoKillNotif.show, LogStore.push.
    internal fun fireIfSet(ctx: Context, packageName: String) {
        val secs = map[packageName] ?: return

        if (activeCounters.contains(packageName)) {
            AutoKillHelperBridge.resume(packageName)
            AutoKillNotif.show(ctx, packageName)
            LogStore.push("APKManager: resumed autoKill counter for $packageName")
            return
        }

        try {
            val vib = ctx.getSystemService(android.os.Vibrator::class.java)
            if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.O) {
                vib.vibrate(android.os.VibrationEffect.createOneShot(1100L, android.os.VibrationEffect.DEFAULT_AMPLITUDE))
            } else {
                @Suppress("DEPRECATION")
                vib.vibrate(1100L)
            }
        } catch (e: Throwable) {
            LogStore.push("APKManager: vibrate failed for $packageName: ${e.message}")
        }
        AutoKillHelperBridge.start(packageName, secs)
        activeCounters.add(packageName)
        AutoKillNotif.show(ctx, packageName)
        LogStore.push("APKManager: started autoKill counter for $packageName ($secs s)")
    }

    // function:pauseIfActive — pauses pkg's counter + hides its notif, only if one is live. calls: AutoKillHelperBridge.pause, AutoKillNotif.hide, LogStore.push.
    internal fun pauseIfActive(ctx: Context, packageName: String) {
        if (activeCounters.contains(packageName)) {
            AutoKillHelperBridge.pause(packageName)
            AutoKillNotif.hide(ctx, packageName, "paused_on_blur")
            LogStore.push("APKManager: paused autoKill counter for $packageName")
        }
    }
}