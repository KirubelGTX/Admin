package device.admin

import java.io.File

// Locked.kt — the bypass guard list.
// Owns its disk file, RAM set, load, lock and unlock.
// Focus.kt skips black/grey/red actions for locked apps.
object Locked {
    // file — disk path where locked packages persist 💾
    private val file = File("/data/admin/Configurations/Main/locked.txt")

    // apps — RAM copy of locked package names 🐏
    internal val apps = mutableSetOf<String>()

    // function:load — reads file into apps at init(). calls: File.readLines, LogStore.push.
    internal fun load() {
        if (file.exists()) {
            apps.addAll(file.readLines().map { it.trim() }.filter { it.isNotEmpty() })
        }
        LogStore.push("APKManager: loaded locked (${apps.size} entries)")
    }

    // function:lock — adds pkg to RAM + disk, re-applies redlist rule if redlisted. calls: APKManager.isSystemUid, File.appendText, Redlist.applyRule, LogStore.push.
    fun lock(packageName: String) {
        if (Imprisoned.apps.contains(packageName)) return
        if (APKManager.isSystemUid(packageName)) { LogStore.push("APKManager: refusing to lock system package $packageName"); return }
        if (apps.add(packageName)) {
            file.parentFile?.mkdirs()
            file.appendText("$packageName\n")
            LogStore.push("APKManager: locked $packageName")
            if (Redlist.apps.contains(packageName)) {
                APKManager.appContext?.let { Redlist.applyRule(it, packageName) }
            }
        }
    }

    // function:unlock — removes pkg from RAM + rewrites disk. calls: File.writeText, LogStore.push.
    fun unlock(packageName: String) {
        if (apps.remove(packageName)) {
            file.parentFile?.mkdirs()
            file.writeText(apps.joinToString("\n") + if (apps.isNotEmpty()) "\n" else "")
            LogStore.push("APKManager: unlocked $packageName")
        }
    }
}