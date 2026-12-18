package device.admin

import android.content.Context
import java.io.File

// Redlist.kt — the internet-block list.
// Owns its disk file, RAM set, load, add, remove and the /proc/nb block rules.
// Focus.kt unblocks on focus and re-blocks on blur.
object Redlist {
    // file — disk path where redlisted packages persist 💾
    private val file = File("/data/admin/Configurations/Main/redlist.txt")

    // apps — RAM copy of internet-blocked package names 🐏
    internal val apps = mutableSetOf<String>()

    // function:load — reads file into apps at init(). calls: File.readLines, LogStore.push.
    internal fun load() {
        if (file.exists()) {
            apps.addAll(file.readLines().map { it.trim() }.filter { it.isNotEmpty() })
        }
        LogStore.push("APKManager: loaded redlist (${apps.size} entries)")
    }

    // function:applyRule — writes "block uid" to /proc/nb, refuses UID 1000. calls: APKManager.getUidForPackage, Shell.cmd, LogStore.push.
    internal fun applyRule(ctx: Context, packageName: String) {
        val uid = APKManager.getUidForPackage(ctx, packageName) ?: return
        if (uid == 1000) { LogStore.push("APKManager: refusing to redlist UID 1000 ($packageName)"); return }
        Shell.cmd("echo 'block $uid' > /proc/nb").exec()
        LogStore.push("APKManager: redlist enforced for $packageName (uid $uid)")
    }

    // function:removeRule — writes "unblock uid" to /proc/nb. calls: APKManager.getUidForPackage, Shell.cmd, LogStore.push.
    private fun removeRule(ctx: Context, packageName: String) {
        val uid = APKManager.getUidForPackage(ctx, packageName) ?: return
        Shell.cmd("echo 'unblock $uid' > /proc/nb").exec()
        LogStore.push("APKManager: redlist lifted for $packageName (uid $uid)")
    }

    // function:enforceAll — re-applies the block rule for every redlisted package. calls: applyRule.
    internal fun enforceAll(ctx: Context) {
        for (pkg in apps) applyRule(ctx, pkg)
    }

    // function:unblockUid — writes "unblock uid" to /proc/nb, refuses UID 1000. calls: APKManager.getUidForPackage, Shell.cmd, LogStore.push.
    internal fun unblockUid(ctx: Context, packageName: String) {
        val uid = APKManager.getUidForPackage(ctx, packageName) ?: return
        if (uid == 1000) return
        Shell.cmd("echo 'unblock $uid' > /proc/nb").exec()
        LogStore.push("APKManager: unblocked $packageName (uid $uid)")
    }

    // function:add — adds pkg to RAM + disk then blocks it, refuses imprisoned/black/grey/system. calls: APKManager.isSystemUid, File.appendText, applyRule, LogStore.push.
    fun add(ctx: Context, packageName: String) {
        if (Imprisoned.apps.contains(packageName)) { LogStore.push("APKManager: refusing to redlist imprisoned package $packageName"); return }
        if (Blacklist.apps.contains(packageName)) { LogStore.push("APKManager: refusing to redlist blacklisted package $packageName"); return }
        if (Greylist.apps.contains(packageName)) { LogStore.push("APKManager: refusing to redlist greylisted package $packageName"); return }
        if (APKManager.isSystemUid(packageName)) { LogStore.push("APKManager: refusing to redlist system package $packageName"); return }
        if (apps.add(packageName)) {
            file.parentFile?.mkdirs()
            file.appendText("$packageName\n")
            LogStore.push("APKManager: added $packageName to redlist")
            applyRule(ctx, packageName)
        }
    }

    // function:remove — removes pkg from RAM + rewrites disk, then lifts its block. calls: File.writeText, removeRule, LogStore.push.
    fun remove(ctx: Context, packageName: String) {
        if (apps.remove(packageName)) {
            file.parentFile?.mkdirs()
            file.writeText(apps.joinToString("\n") + if (apps.isNotEmpty()) "\n" else "")
            LogStore.push("APKManager: removed $packageName from redlist")
            removeRule(ctx, packageName)
        }
    }
}