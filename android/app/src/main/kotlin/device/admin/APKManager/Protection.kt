package device.admin

import java.io.File

// Protection.kt — the OOM-protect list.
// Owns its disk file, RAM set, load, add and remove.
// Focus.kt protects the pids of these apps on focus.
object Protection {
    // file — disk path where protected packages persist 💾
    private val file = File("/data/admin/Configurations/Main/protection.txt")

    // apps — RAM copy of protected package names 🔒
    internal val apps = mutableSetOf<String>()

    // function:load — reads file into apps at init(). calls: File.readLines, LogStore.push.
    internal fun load() {
        if (file.exists()) {
            apps.addAll(file.readLines().map { it.trim() }.filter { it.isNotEmpty() })
        }
        LogStore.push("APKManager: loaded protection (${apps.size} entries)")
    }

    // function:add — adds pkg to RAM + disk. calls: File.appendText, LogStore.push.
    fun add(packageName: String) {
        if (apps.add(packageName)) {
            file.parentFile?.mkdirs()
            file.appendText("$packageName\n")
            LogStore.push("APKManager: added $packageName to protection")
        }
    }

    // function:remove — removes pkg from RAM + disk, live mounts stay until pid dies. calls: File.writeText, LogStore.push.
    fun remove(packageName: String) {
        if (apps.remove(packageName)) {
            file.parentFile?.mkdirs()
            file.writeText(apps.joinToString("\n") + if (apps.isNotEmpty()) "\n" else "")
            LogStore.push("APKManager: removed $packageName from protection")
        }
    }
}