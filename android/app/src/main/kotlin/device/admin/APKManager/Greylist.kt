package device.admin

import java.io.File

// Greylist.kt — the freeze list (SIGSTOP on blur).
// Owns its disk file, RAM set, load, add and remove.
// Focus.kt reads it to stop/continue apps.
object Greylist {
    // file — disk path where greylisted packages persist 💾
    private val file = File("/data/admin/Configurations/Main/greylist.txt")

    // apps — RAM copy of greylisted package names 🐏
    internal val apps = mutableSetOf<String>()

    // function:load — reads file into apps at init(). calls: File.readLines, LogStore.push.
    internal fun load() {
        if (file.exists()) {
            apps.addAll(file.readLines().map { it.trim() }.filter { it.isNotEmpty() })
        }
        LogStore.push("APKManager: loaded greylist (${apps.size} entries)")
    }

    // function:add — adds pkg to RAM + disk unless imprisoned/redlisted/system. calls: APKManager.isSystemUid, File.appendText, LogStore.push.
    fun add(packageName: String) {
        if (Imprisoned.apps.contains(packageName)) return
        if (Redlist.apps.contains(packageName)) { LogStore.push("APKManager: refusing to greylist redlisted package $packageName"); return }
        if (APKManager.isSystemUid(packageName)) { LogStore.push("APKManager: refusing to greylist system package $packageName"); return }
        if (apps.add(packageName)) {
            file.parentFile?.mkdirs()
            file.appendText("$packageName\n")
            LogStore.push("APKManager: added $packageName to greylist")
        }
    }

    // function:remove — removes pkg from RAM + rewrites disk. calls: File.writeText, LogStore.push.
    fun remove(packageName: String) {
        if (apps.remove(packageName)) {
            file.parentFile?.mkdirs()
            file.writeText(apps.joinToString("\n") + if (apps.isNotEmpty()) "\n" else "")
            LogStore.push("APKManager: removed $packageName from greylist")
        }
    }
}