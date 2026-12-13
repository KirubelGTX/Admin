// SUS.kt — thin JNI bridge to SU.cc. Owns the /data/admin/su unix socket
// listener. AdminApplication starts it before firing esclator. One-shot:
// esclator writes "START" or "HOLD", native calls onSUResult() here, and
// every registered listener gets it. Any garbage client is dropped by the
// native side without us ever seeing it. 🔒
package device.admin

// object:SUS — singleton bridge for the SU JNI socket listener.
object SUS {

    init {
        System.loadLibrary("SU")
    }

    // native:nativeStart — spawns the native listener thread on /data/admin/su.
    private external fun nativeStart()

    // listeners — every registered callback fired on START or HOLD. 🔒
    private val listeners = java.util.concurrent.CopyOnWriteArrayList<(String) -> Unit>()

    // function:start — public door. kicks native listener once. calls: nativeStart.
    fun start() {
        android.util.Log.d("SUS", "start() called")
        nativeStart()
    }

    // function:addListener — registers a callback fired on every SU result. calls: nothing.
    fun addListener(cb: (String) -> Unit) {
        listeners.add(cb)
    }

    // function:onSUResult — called FROM native (JNI) when START/HOLD arrives.
    // forwards to every registered listener. calls: listeners.
    @JvmStatic
    fun onSUResult(result: String) {
        android.util.Log.d("SUS", "onSUResult: $result")
        for (cb in listeners) {
            try { cb(result) } catch (e: Throwable) {
                android.util.Log.e("SUS", "listener failed: ${e.message}")
            }
        }
    }
}