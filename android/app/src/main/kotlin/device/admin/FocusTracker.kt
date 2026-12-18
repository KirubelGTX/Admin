package device.admin

// FocusTracker.kt — pure forwarder. Focus tracking lives in the external
// Focus daemon (main.cc + FocusSocket.so), which broadcasts pkg names over
// /data/admin/Focus/command. FocusTrackerSocket.cc connects to that socket
// and calls onFocusReceived here, which hands the pkg straight to
// APKManager.onFocusChanged on the native reader thread — no queue, no
// worker, no watchdog. 🧠
object FocusTracker {

    init {
        System.load("/data/admin/lib64/libfocustracker.so")
    }

    // nativeStart — kicks the native client that reads /data/admin/Focus/command.
    private external fun nativeStart()

    // guards against double-registering if init() gets called twice
    @Volatile
    private var registered = false

    // function:init — starts the native client that reads /data/admin/Focus/command. calls: nativeStart, LogStore.push.
    fun init() {
        if (registered) return
        registered = true
        nativeStart()
        LogStore.push("🎯 FocusTracker: native client started (external daemon)")
    }

    // function:onFocusReceived — called FROM native side (FocusTrackerSocket.cc)
    // on the native reader thread. hands the pkg straight to APKManager with
    // no queue and no worker. calls: APKManager.onFocusChanged.
    @JvmStatic
    fun onFocusReceived(pkg: String) {
        try {
            if (pkg.isNotEmpty()) Focus.onFocusChanged(pkg)
        } catch (e: Throwable) {
            LogStore.push("💀 FocusTracker onFocusReceived failed: ${e.message}")
        }
    }
}