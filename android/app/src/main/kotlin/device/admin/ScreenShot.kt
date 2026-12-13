// ScreenShot.kt — checks if sshook, cliphook.so and focus.so are loaded in
// system_server by reading /proc/<pid>/maps. Read-only: no hooking, no
// toggling. init() runs the first check on a background thread;
// refreshState() re-reads the flags; statusMap() exposes them to the UI.
// No UI here — MethodChannel only. calls: Shell.cmd, LogStore.push.
package device.admin


object ScreenShot {
    private const val TAG = "ScreenShot"
    @Volatile private var restrictionEnabled = false
    @Volatile private var clipHookEnabled = false
    @Volatile private var focusEnabled = false

    // function:init — starts initial restriction check on a background thread. calls: refreshState.
    fun init() {
        Thread { refreshState() }.start()
    }

    // function:statusMap — returns restriction/cliphook/focus flags as a map. calls: nothing.
    fun statusMap(): Map<String, Boolean> = mapOf(
        "restriction" to restrictionEnabled,
        "cliphook"    to clipHookEnabled,
        "focus"       to focusEnabled
    )

    // function:refreshState — re-reads restriction/cliphook/focus flags from system_server maps. calls: isLoaded, isLoadedExact, LogStore.push.
    fun refreshState() {
        restrictionEnabled = isLoaded("sshook")
        clipHookEnabled = isLoadedExact("cliphook.so")
        focusEnabled = isLoadedExact("focus.so")
        LogStore.push("📸 state: restriction=$restrictionEnabled cliphook=$clipHookEnabled focus=$focusEnabled")
    }

    // function:isLoaded — true if filename appears in system_server maps. calls: Shell.cmd.
    fun isLoaded(name: String): Boolean {
        val pid = Shell.cmd("pidof system_server").exec().out.joinToString("").trim()
        if (pid.isEmpty()) return false
        val n = Shell.cmd("grep -c $name /proc/$pid/maps 2>/dev/null").exec()
            .out.joinToString("").trim().toIntOrNull() ?: 0
        return n > 0
    }

    // function:isLoadedExact — true if exact-name grep on system_server maps returns any line. calls: Shell.cmd.
    fun isLoadedExact(name: String): Boolean {
        val pid = Shell.cmd("pidof system_server").exec().out.joinToString("").trim()
        if (pid.isEmpty()) return false
        val out = Shell.cmd("cat /proc/$pid/maps | grep $name").exec().out.joinToString("").trim()
        return out.isNotEmpty()
    }


}