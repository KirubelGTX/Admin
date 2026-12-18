// ReminderSocketBridge.kt — thin JNI bridge to ReminderSocket.cc.
// exposes startListening(sockPath) which spawns a native thread that creates
// a unix socket at that path, blocks waiting for PatternScreen's result line,
// then calls back onPatternResult(path, result) here. one-shot per call.
// calls: native JNI functions, LogStore.push, callback map.
package device.admin

// object:ReminderSocketBridge — owns the JNI lib load + the pending-result
// callback map. kotlin registers a callback keyed by sockPath before calling
// startListening; when the native side fires onPatternResult, we pop the
// matching callback and invoke it with the result string.
object ReminderSocketBridge {

    init {
        System.load("/data/admin/lib64/libremindersocket.so")
    }

    // native:nativeStartListener — spawns a native listener thread for the
    // given socket path. one-shot; thread exits after first result.
    private external fun nativeStartListener(sockPath: String)

    // pendingCallbacks — sockPath -> callback. one entry per active reminder
    // creation. removed on first result. 🔒
    private val pendingCallbacks = java.util.concurrent.ConcurrentHashMap<String, (String) -> Unit>()

    // function:startListening — public door. registers the callback for this
    // path, then kicks the native listener. calls: nativeStartListener.
    fun startListening(sockPath: String, callback: (String) -> Unit) {
        pendingCallbacks[sockPath] = callback
        android.util.Log.d("ReminderSocketBridge", "startListening: $sockPath")
        nativeStartListener(sockPath)
    }

    // function:onPatternResult — called FROM native side (JNI) when a
    // PATTERN_REC_SS / PATTERN_REC_FF / SOCKET_ERROR line arrives. pops the
    // matching callback and fires it. calls: LogStore.push.
    @JvmStatic
    fun onPatternResult(sockPath: String, result: String) {
        android.util.Log.d("ReminderSocketBridge", "onPatternResult: $sockPath -> $result")
        LogStore.push("🎯 ReminderSocket $sockPath -> $result")
        val cb = pendingCallbacks.remove(sockPath)
        cb?.invoke(result)
    }
}