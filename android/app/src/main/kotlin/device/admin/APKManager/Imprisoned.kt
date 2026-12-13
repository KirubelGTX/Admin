package device.admin

import android.content.Context
import java.io.File

// Imprisoned.kt — the disabled-apps list.
// Owns its disk file, RAM set, load, imprison, unimprison, open and display list.
// Focus.kt re-disables these apps on blur.
object Imprisoned {
    // file — disk path where imprisoned packages persist 💾
    private val file = File("/data/admin/Configurations/Main/imprisoned.txt")

    // apps — RAM copy of imprisoned package names 🐏
    internal val apps = mutableSetOf<String>()

    // function:load — reads file into apps at init(). calls: File.readLines, LogStore.push.
    internal fun load() {
        if (file.exists()) {
            apps.addAll(file.readLines().map { it.trim() }.filter { it.isNotEmpty() })
        }
        LogStore.push("APKManager: loaded imprisoned (${apps.size} entries)")
    }

    // function:imprison — adds pkg to RAM + disk then pm disable-user, refuses redlisted/system. calls: APKManager.isSystemUid, File.appendText, Shell.cmd, LogStore.push.
    fun imprison(packageName: String) {
        if (Redlist.apps.contains(packageName)) { LogStore.push("APKManager: refusing to imprison redlisted package $packageName"); return }
        if (APKManager.isSystemUid(packageName)) { LogStore.push("APKManager: refusing to imprison system package $packageName"); return }
        if (apps.add(packageName)) {
            file.parentFile?.mkdirs()
            file.appendText("$packageName\n")
            Shell.cmd("pm disable-user $packageName").exec()
            LogStore.push("APKManager: imprisoned $packageName (disabled)")
        }
    }

    // function:getApps — returns imprisoned apps as {packageName, icon} maps for display. calls: Icons.getIconBase64.
    fun getApps(ctx: Context): List<Map<String, String?>> {
        return apps.map { pkg ->
            mapOf("packageName" to pkg, "icon" to Icons.getIconBase64(ctx, pkg))
        }
    }

    // function:unimprison — removes pkg from RAM + disk, pm enable, drops it from all dependency lists. calls: File.writeText, Shell.cmd, Dependencies.save, LogStore.push.
    fun unimprison(packageName: String) {
        if (apps.remove(packageName)) {
            file.parentFile?.mkdirs()
            file.writeText(apps.joinToString("\n") + if (apps.isNotEmpty()) "\n" else "")
            Shell.cmd("pm enable $packageName").exec()
            LogStore.push("APKManager: unimprisoned $packageName (re-enabled)")

            var depsChanged = false
            for (depSet in Dependencies.map.values) {
                if (depSet.remove(packageName)) depsChanged = true
            }
            if (depsChanged) {
                Dependencies.save()
                LogStore.push("APKManager: removed $packageName from all dependency lists")
            }
        }
    }

    // function:open — pm enable + launches the app, Focus re-disables on blur. calls: Shell.cmd, PackageManager.getLaunchIntentForPackage, LogStore.push.
    fun open(ctx: Context, packageName: String) {
        if (!apps.contains(packageName)) return
        Shell.cmd("pm enable $packageName").exec()
        LogStore.push("APKManager: enabled imprisoned app $packageName for launch")
        val launchIntent = ctx.packageManager.getLaunchIntentForPackage(packageName)
        if (launchIntent != null) {
            launchIntent.addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK)
            ctx.startActivity(launchIntent)
        }
    }
}