package device.admin

import android.content.Context
import java.io.File

// Focus.kt — focus brain. Keeps the 3-slot focus ring and HOLD state.
// On focus/blur it runs per-list actions + dependencies in two threads,
// then blasts icon + app name to the PC.
object Focus {
    // focused — package name currently in focus 🎯
    @Volatile
    private var focused: String? = null

    // focusRing — 3-slot ring buffer of the most recent focus events
    private val focusRing = arrayOfNulls<String>(3)

    // focusRingHeader — index (0..2) of the most recently written ring slot 🎯
    @Volatile
    private var focusRingHeader = -1

    // heldPackage — package marked as held via HOLD CURRENT 🔒
    @Volatile
    private var heldPackage: String? = null

    // heldPids — pids captured at HOLD CURRENT time 🔒
    @Volatile
    private var heldPids: List<Int> = emptyList()

    // holdFile — disk path where HOLD pids are saved, one "<pkg> <pid>" line per pid 💾
    private val holdFile = File("/data/admin/autokill/hold.list")

    // focusLock — guards onFocusChanged so FBR socket and the backup poller never race 🔒
    private val focusLock = Any()

    // function:writeHoldFile — appends one "<pkg> <pid>" line per pid. calls: File.appendText, LogStore.push.
    private fun writeHoldFile(packageName: String, pids: List<Int>) {
        holdFile.parentFile?.mkdirs()
        holdFile.appendText(pids.joinToString("") { "$packageName $it\n" })
        LogStore.push("APKManager: wrote hold.list for $packageName (${pids.size} pids)")
    }

    // function:protectPidsFor — pidof pkg, sends "protect pid" to the protect socket per pid. calls: Shell.cmd, LogStore.push.
    private fun protectPidsFor(ctx: Context, packageName: String) {
        val r0 = Shell.cmd("pidof $packageName").exec()
        val pids = r0.out.joinToString(" ").trim().split(" ").filter { it.isNotEmpty() }
        if (pids.isEmpty()) {
            LogStore.push("APKManager: pidof $packageName returned nothing, skip protect")
            return
        }
        for (pid in pids) {
            val r = Shell.cmd("printf 'protect $pid\\n' | nc -U /data/admin/protection/command").exec()
            val reply = r.out.joinToString(" ").trim().ifEmpty { "(no reply)" }
            LogStore.push("APKManager: protect $pid ($packageName) → $reply")
        }
    }

    // function:onHoldCurrent — pidof focused pkg, saves pkg + pids as held. calls: Shell.cmd, writeHoldFile.
    fun onHoldCurrent() {
        val pkg = focused ?: return
        val r = Shell.cmd("pidof $pkg").exec()
        val pids = r.out.joinToString(" ").trim().split(" ")
            .mapNotNull { it.toIntOrNull() }
        if (pids.isEmpty()) return
        heldPackage = pkg
        heldPids = pids
        writeHoldFile(pkg, pids)
    }

    // function:onFocusChanged — locked, writes ring, spawns newFocus + blurFocus threads. calls: handleNewFocus, handleBlurFocus.
    fun onFocusChanged(newPkg: String) {
        synchronized(focusLock) {
            val ctx = APKManager.appContext ?: return

            if (newPkg == focused) return

            val next = (focusRingHeader + 1) % 3
            focusRing[next] = newPkg
            focusRingHeader = next
            focused = newPkg

            val newCtx = ctx
            Thread {
                try { handleNewFocus(newCtx, newPkg) }
                catch (e: Throwable) { LogStore.push("💀 APKManager newFocus($newPkg) failed: ${e.message}") }
            }.start()

            val prevIdx = (next + 3 - 1) % 3
            val prevPkg = focusRing[prevIdx]
            if (prevPkg != null && prevPkg != newPkg) {
                Thread {
                    try { handleBlurFocus(newCtx, prevPkg) }
                    catch (e: Throwable) { LogStore.push("💀 APKManager blurFocus($prevPkg) failed: ${e.message}") }
                }.start()
            }
        }
    }

    // function:pollCurrentFocusPkg — runs dumpsys mCurrentFocus piped through sed, returns pkg name only or null if empty. calls: Shell.cmd.
    private fun pollCurrentFocusPkg(): String? {
        val r = Shell.cmd("dumpsys window | grep mCurrentFocus | sed -E 's#.*u[0-9]+ ([^/]+)/.*#\\1#'").exec()
        val pkg = r.out.joinToString(" ").trim()
        if (pkg.isEmpty() || pkg.contains("}")) return null
        return pkg
    }

    // function:startBackupPoller — daemon thread, every 5s checks focus via dumpsys, feeds onFocusChanged. calls: pollCurrentFocusPkg, onFocusChanged.
    fun startBackupPoller() {
        Thread {
            while (true) {
                try {
                    val pkg = pollCurrentFocusPkg()
                    if (pkg != null) onFocusChanged(pkg)
                } catch (e: Throwable) {
                    LogStore.push("💀 Focus backup poller failed: ${e.message}")
                }
                Thread.sleep(5000)
            }
        }.apply { isDaemon = true }.start()
    }

    // function:handleNewFocus — thread A: volume, protect, list actions, frees deps, blasts to PC. calls: AppVolume.apply, protectPidsFor, Scanner.getRunningProcesses, Redlist.unblockUid, Dependencies.get, blastFocusToPC, AutoKill.fireIfSet.
    private fun handleNewFocus(ctx: Context, newPkg: String) {
        AppVolume.apply(ctx, newPkg)

        if (Protection.apps.contains(newPkg)) {
            protectPidsFor(ctx, newPkg)
        }

        var processesSnapshot: List<Scanner.RunningProcess>? = null
        fun procSnapshot(): List<Scanner.RunningProcess> {
            if (processesSnapshot == null) processesSnapshot = Scanner.getRunningProcesses(ctx)
            return processesSnapshot
        }

        when {
            Redlist.apps.contains(newPkg) -> {
                if (!Locked.apps.contains(newPkg)) Redlist.unblockUid(ctx, newPkg)
            }
            Greylist.apps.contains(newPkg) -> {
                if (!Locked.apps.contains(newPkg)) {
                    val pids = procSnapshot().filter { it.name.startsWith(newPkg) }
                    for (p in pids) Shell.cmd("kill -CONT ${p.pid}").exec()
                }
            }
            Blacklist.apps.contains(newPkg) -> {
                if (Locked.apps.contains(newPkg)) {
                    val pids = procSnapshot().filter { it.name.startsWith(newPkg) }
                    for (p in pids) Shell.cmd("kill -9 ${p.pid}").exec()
                }
            }
            Imprisoned.apps.contains(newPkg) -> {}
            else -> {}
        }
        for (dep in Dependencies.get(newPkg)) {
            if (dep == newPkg) continue
            if (Redlist.apps.contains(dep) && !Locked.apps.contains(dep)) Redlist.unblockUid(ctx, dep)
            if (Imprisoned.apps.contains(dep)) Shell.cmd("pm enable $dep").exec()
            if (Greylist.apps.contains(dep) && !Locked.apps.contains(dep)) {
                val pids = procSnapshot().filter { it.name.startsWith(dep) }
                for (p in pids) Shell.cmd("kill -CONT ${p.pid}").exec()
            }
        }

        if (!(Blacklist.apps.contains(newPkg) && Locked.apps.contains(newPkg))) {
            blastFocusToPC(newPkg)
        }

        AutoKill.fireIfSet(ctx, newPkg)
    }

    // function:handleBlurFocus — thread B: pauses autokill, list actions on oldPkg, re-restricts deps. calls: AutoKill.pauseIfActive, Redlist.applyRule, Scanner.getRunningProcesses, Shell.cmd, Dependencies.get, LogStore.push.
    private fun handleBlurFocus(ctx: Context, oldPkg: String) {
        AutoKill.pauseIfActive(ctx, oldPkg)

        if (heldPackage == oldPkg) {
            val r = Shell.cmd("pidof $oldPkg").exec()
            val currentPids = r.out.joinToString(" ").trim().split(" ")
                .mapNotNull { it.toIntOrNull() }
            if (currentPids.any { it in heldPids }) return
            heldPackage = null
            heldPids = emptyList()
        }

        var processesSnapshot: List<Scanner.RunningProcess>? = null
        fun procSnapshot(): List<Scanner.RunningProcess> {
            if (processesSnapshot == null) processesSnapshot = Scanner.getRunningProcesses(ctx)
            return processesSnapshot
        }

        when {
            Redlist.apps.contains(oldPkg) -> Redlist.applyRule(ctx, oldPkg)
            Greylist.apps.contains(oldPkg) -> {
                val pids = procSnapshot().filter { it.name.startsWith(oldPkg) }
                for (p in pids) Shell.cmd("kill -STOP ${p.pid}").exec()
            }
            Blacklist.apps.contains(oldPkg) -> {
                val pids = procSnapshot().filter { it.name.startsWith(oldPkg) }
                for (p in pids) Shell.cmd("kill -9 ${p.pid}").exec()
            }
            Imprisoned.apps.contains(oldPkg) -> {
                Shell.cmd("pm disable-user $oldPkg").exec()
                LogStore.push("APKManager: $oldPkg lost focus, re-imprisoned")
            }
            else -> { /* nothing */ }
        }

        for (dep in Dependencies.get(oldPkg)) {
            if (dep == oldPkg) continue
            if (Redlist.apps.contains(dep)) Redlist.applyRule(ctx, dep)
            if (Greylist.apps.contains(dep)) {
                val pids = procSnapshot().filter { it.name.startsWith(dep) }
                for (p in pids) Shell.cmd("kill -STOP ${p.pid}").exec()
            }
            if (Imprisoned.apps.contains(dep)) Shell.cmd("pm disable-user $dep").exec()
        }
    }

    // function:getFocusedAppInfo — returns "name:pkg:uid" of the focused app or "noapp". calls: PackageManager.getApplicationLabel, APKManager.getUidForPackage.
    fun getFocusedAppInfo(): String {
        val pkg = focused ?: return "noapp"
        val ctx = APKManager.appContext ?: return "noapp"
        val label = try {
            val info = ctx.packageManager.getApplicationInfo(pkg, 0)
            ctx.packageManager.getApplicationLabel(info).toString()
        } catch (e: Throwable) { pkg }
        val uid = APKManager.getUidForPackage(ctx, pkg) ?: return "noapp"
        return "$label:$pkg:$uid"
    }

    // function:appLabelFor — label from Scanner.cachedApps, PackageManager fallback. calls: PackageManager.getApplicationLabel.
    private fun appLabelFor(pkg: String): String {
        Scanner.cachedApps.firstOrNull { it.packageName == pkg }?.let { return it.label }
        val ctx = APKManager.appContext ?: return pkg
        return try {
            val info = ctx.packageManager.getApplicationInfo(pkg, 0)
            ctx.packageManager.getApplicationLabel(info).toString()
        } catch (_: Throwable) { pkg }
    }

    // function:blastFocusToPC — sends icon + cm:AC to PC on the current thread. calls: appLabelFor, Icons.decodeIconToRaw, IconManagerBridge.sendIcon, DaemonSocket.sendMessage.
    private fun blastFocusToPC(pkg: String) {
        try {
            val appName = appLabelFor(pkg)
            val frameId = try {
                val raw = Icons.rawIconCache.getOrPut(pkg) { Icons.decodeIconToRaw(pkg) }
                IconManagerBridge.sendIcon(raw)
            } catch (e: Throwable) {
                LogStore.push("⚠️ APKManager: icon grab failed: ${e.message}")
                0
            }
            DaemonSocket.sendMessage("cm:AC|AA:LA|$appName:$pkg:96x96:$frameId")
        } catch (e: Throwable) {
            LogStore.push("💀 APKManager blastFocusToPC failed: ${e.message}")
        }
    }
}