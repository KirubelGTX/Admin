// AutoKillHelperBridge.kt — thin JNI bridge to AutoKillHelper.cc. Loads native
// lib, exposes start/pause/resume/cancel per package, onKilled() (native→here),
// and killPkg() (native→here: am force-stop + killall -9, no pid lookup). 💀⏱️
package device.admin

// object:AutoKillHelperBridge — owns the native lib + the killed-listener callbacks.
object AutoKillHelperBridge {

    init {
        System.load("/data/admin/lib64/AutoKillHelper.so")
    }

    // native:nativeStart — adds/replaces a countdown counter for pkg at `seconds`.
    private external fun nativeStart(pkg: String, seconds: Int)

    // native:nativePause — pauses pkg's counter, ticker stops decrementing it.
    private external fun nativePause(pkg: String)

    // native:nativeResume — resumes pkg's counter where it left off.
    private external fun nativeResume(pkg: String)

    // native:nativeCancel — removes pkg's counter entirely, no kill fires.
    private external fun nativeCancel(pkg: String)

    // native:nativeGetRemaining — returns pkg's secondsLeft, or -1 if no live counter.
    private external fun nativeGetRemaining(pkg: String): Int

    // listeners — fired with pkg name whenever native SIGKILLs it. 🔒
    private val listeners = java.util.concurrent.CopyOnWriteArrayList<(String) -> Unit>()

    // function:start — public door. starts/replaces pkg's counter. calls: nativeStart.
    fun start(packageName: String, seconds: Int) {
        android.util.Log.d("AutoKillHelperBridge", "start($packageName, $seconds)")
        nativeStart(packageName, seconds)
    }

    // function:pause — public door. pauses pkg's counter. calls: nativePause.
    fun pause(packageName: String) {
        android.util.Log.d("AutoKillHelperBridge", "pause($packageName)")
        nativePause(packageName)
    }

    // function:resume — public door. resumes pkg's counter. calls: nativeResume.
    fun resume(packageName: String) {
        android.util.Log.d("AutoKillHelperBridge", "resume($packageName)")
        nativeResume(packageName)
    }

    // function:cancel — public door. cancels pkg's counter. calls: nativeCancel.
    fun cancel(packageName: String) {
        android.util.Log.d("AutoKillHelperBridge", "cancel($packageName)")
        nativeCancel(packageName)
    }

    // function:getRemaining — public door. returns pkg's secondsLeft or -1. calls: nativeGetRemaining.
    fun getRemaining(packageName: String): Int = nativeGetRemaining(packageName)

    // function:addListener — registers a callback fired with pkg name on every kill. calls: nothing.
    fun addListener(cb: (String) -> Unit) {
        listeners.add(cb)
    }

    // function:removeListener — unregisters a previously added callback. calls: nothing.
    fun removeListener(cb: (String) -> Unit) {
        listeners.remove(cb)
    }

    // function:onKilled — called FROM native side (JNI) after a pkg's pids are SIGKILLed. calls: listeners.
    @JvmStatic
    fun onKilled(pkg: String) {
        android.util.Log.d("AutoKillHelperBridge", "onKilled: $pkg")
        for (cb in listeners) {
            try { cb(pkg) } catch (e: Throwable) {
                android.util.Log.e("AutoKillHelperBridge", "listener failed: ${e.message}")
            }
        }
    }

    // function:killPkg — called FROM native side (JNI). runs "am force-stop pkg" then "killall -9 pkg", logs each exact command to LogStore. calls: Shell.cmd, LogStore.push.
    @JvmStatic
    fun killPkg(pkg: String) {
        val cmd1 = "am force-stop $pkg"
        val cmd2 = "killall -9 $pkg"
        Shell.cmd(cmd1).exec()
        LogStore.push("AutoKillHelperBridge: executed \"$cmd1\"")
        Shell.cmd(cmd2).exec()
        LogStore.push("AutoKillHelperBridge: executed \"$cmd2\"")
        android.util.Log.d("AutoKillHelperBridge", "killPkg: $pkg")
    }
}