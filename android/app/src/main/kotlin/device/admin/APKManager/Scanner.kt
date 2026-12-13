package device.admin

import android.content.Context
import android.content.pm.ApplicationInfo
import android.content.pm.PackageManager

// Scanner.kt — reads installed apps and live processes, sends signals.
// Owns AppEntry, RunningProcess, the apps cache, getInstalledApps,
// getRunningProcesses and sendSignal.
object Scanner {
    // data class:RunningProcess — one live process from ps: pid + process name.
    data class RunningProcess(val pid: Int, val name: String)

    // data class:AppEntry — one installed app: label, package, isSystem, running state, pid, icon, uid.
    data class AppEntry(val label: String, val packageName: String, val isSystem: Boolean, var running: Boolean, var pid: Int?, var icon: String?, val uid: Int, val path: String)

    // lastProcesses — most recent ps snapshot 🔒
    @Volatile
    private var lastProcesses: List<RunningProcess> = emptyList()

    // cachedApps — RAM cache of the installed-apps list, filled at init() 🐏
    @Volatile
    internal var cachedApps: List<AppEntry> = emptyList()

    // function:getInstalledApps — queries PackageManager for every app, retries on failure. calls: PackageManager.getInstalledApplications, getRunningProcesses, Icons.getIconBase64.
    fun getInstalledApps(ctx: Context): List<AppEntry> {
        val pm = ctx.packageManager
        var apps: List<ApplicationInfo>? = null
        while (apps == null) {
            try {
                apps = if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.TIRAMISU) {
                    pm.getInstalledApplications(PackageManager.ApplicationInfoFlags.of(0L))
                } else {
                    @Suppress("DEPRECATION")
                    pm.getInstalledApplications(0)
                }
            } catch (e: Exception) {
                LogStore.push("APKManager: getInstalledApps failed, retrying in 10s: ${e.message}")
                Thread.sleep(10000)
            }
        }
        val running = getRunningProcesses(ctx)
        return apps.map { info ->
            val label = pm.getApplicationLabel(info).toString()
            val isSystem = (info.flags and ApplicationInfo.FLAG_SYSTEM) != 0
            val matched = running.firstOrNull { it.name.startsWith(info.packageName) }
            AppEntry(label, info.packageName, isSystem, matched != null, matched?.pid, Icons.getIconBase64(ctx, info.packageName), info.uid, info.sourceDir)
        }.sortedBy { it.label.lowercase() }
    }

    // function:getRunningProcesses — runs "ps -A" via root shell, parses pid + name. calls: Shell.cmd.
    fun getRunningProcesses(ctx: Context): List<RunningProcess> {
        val result = Shell.cmd("ps -A -o PID,NAME").exec()
        val list = mutableListOf<RunningProcess>()
        for (line in result.out) {
            val trimmed = line.trim()
            if (trimmed.isEmpty() || trimmed.startsWith("PID")) continue
            val parts = trimmed.split(Regex("\\s+"), limit = 2)
            if (parts.size < 2) continue
            val pid = parts[0].toIntOrNull() ?: continue
            val name = parts[1]
            list.add(RunningProcess(pid, name))
        }
        lastProcesses = list
        return list
    }

    // function:sendSignal — sends a signal to a pid via root shell kill. calls: Shell.cmd, LogStore.push.
    fun sendSignal(pid: Int, signal: String): Boolean {
        val result = Shell.cmd("kill -$signal $pid").exec()
        LogStore.push("APKManager: sent $signal to pid $pid (isSuccess=${result.isSuccess})")
        return result.isSuccess
    }
}