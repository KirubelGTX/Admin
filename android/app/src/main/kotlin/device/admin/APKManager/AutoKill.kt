package device.admin

import android.content.Context
import java.io.File

// AutoKill.kt — per-app auto-kill timers (seconds).
// Owns its disk file, RAM map, load, save, set, remove and fire.
// Focus.kt fires the timer when the app gets focus.
object AutoKill {
    // file — disk path where auto-kill timers persist 💾
    private val file = File("/data/admin/Configurations/Main/autokill.list")

    // map — RAM copy: packageName -> auto-kill delay in seconds 🐏
    internal val map = java.util.concurrent.ConcurrentHashMap<String, Int>()

    // function:load — reads file into map at init(). calls: File.readLines, LogStore.push.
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

    // function:remove — clears the delay for a pkg, saves. calls: save, LogStore.push.
    fun remove(packageName: String) {
        if (map.remove(packageName) != null) {
            save()
            LogStore.push("APKManager: removed autoKill for $packageName")
        }
    }

    // function:fireIfSet — if pkg has a timer, vibrates then runs autokilld. calls: Vibrator.vibrate, Shell.cmd, LogStore.push.
    internal fun fireIfSet(ctx: Context, packageName: String) {
        val secs = map[packageName] ?: return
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
        Shell.cmd("/data/admin/daemons/autokilld $packageName $secs &").exec()
        LogStore.push("APKManager: fired autokilld for $packageName ($secs s)")
    }
}