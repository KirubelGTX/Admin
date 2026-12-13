package device.admin

import android.content.Context
import java.io.File

// AppVolume.kt — per-app music volume presets.
// Owns its disk file, RAM map, load, save and apply.
// Focus.kt applies the preset when the app gets focus.
object AppVolume {
    // file — disk path where volume presets persist 💾
    private val file = File("/data/admin/Configurations/Main/app_volumes.txt")

    // map — RAM copy: packageName -> preset volume level (0..max) 🐏
    internal val map = java.util.concurrent.ConcurrentHashMap<String, Int>()

    // function:load — reads file into map at init(). calls: File.readLines, LogStore.push.
    internal fun load() {
        if (file.exists()) {
            for (line in file.readLines()) {
                val trimmed = line.trim()
                if (trimmed.isEmpty() || !trimmed.contains(":")) continue
                val pkg = trimmed.substringBefore(":")
                val vol = trimmed.substringAfter(":").trim().toIntOrNull() ?: continue
                if (pkg.isNotEmpty()) map[pkg] = vol
            }
        }
        LogStore.push("APKManager: loaded appVolumes (${map.size} presets)")
    }

    // function:save — rewrites the whole file from map. calls: File.writeText.
    internal fun save() {
        file.parentFile?.mkdirs()
        val lines = map.entries.map { "${it.key}:${it.value}" }
        file.writeText(lines.joinToString("\n") + if (lines.isNotEmpty()) "\n" else "")
    }

    // function:apply — sets STREAM_MUSIC to the pkg preset if one exists. calls: AudioManager.setStreamVolume, LogStore.push.
    internal fun apply(ctx: Context, packageName: String) {
        val preset = map[packageName] ?: return
        try {
            val am = ctx.getSystemService(Context.AUDIO_SERVICE) as android.media.AudioManager
            am.setStreamVolume(android.media.AudioManager.STREAM_MUSIC, preset, 0)
            LogStore.push("APKManager: applied volume $preset for $packageName")
        } catch (e: Throwable) {
            LogStore.push("APKManager: applyAppVolume failed for $packageName: ${e.message}")
        }
    }
}