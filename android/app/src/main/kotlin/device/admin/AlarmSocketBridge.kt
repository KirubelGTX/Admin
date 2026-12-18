// AlarmSocketBridge.kt — thin JNI bridge to alarmSocket.cc. Loads native lib,
// exposes start() to kick the persistent connection thread, send() to write
// one line to alarmd, and onAlarmMessage() which native calls for every line
// alarmd broadcasts. Dispatches lines to any registered listener. 🕒
package device.admin

// object:AlarmSocketBridge — owns the native lib + the listener callbacks.
object AlarmSocketBridge {

    init {
        System.load("/data/admin/lib64/libalarmsocket.so")
    }

    // native:nativeStart — spawns the persistent connection thread once.
    private external fun nativeStart()

    // native:nativeSend — writes one line to the current alarmd socket.
    private external fun nativeSend(msg: String): Boolean

    // listeners — any object that wants every alarmd line. 🔒
    private val listeners = java.util.concurrent.CopyOnWriteArrayList<(String) -> Unit>()

    // connectionListeners — fired on alarmd connect/disconnect (bool = connected). 🔒
    private val connectionListeners = java.util.concurrent.CopyOnWriteArrayList<(Boolean) -> Unit>()

    // function:start — public door. kicks native listener thread once. calls: nativeStart.
    fun start() {
        android.util.Log.d("AlarmSocketBridge", "start() called")
        nativeStart()
    }

    // function:send — writes one line to alarmd. returns true on success.
    // calls: nativeSend.
    fun send(msg: String): Boolean {
        val ok = nativeSend(msg)
        android.util.Log.d("AlarmSocketBridge", "send($msg) -> $ok")
        return ok
    }

    // function:addListener — registers a callback fired on every alarmd line. calls: nothing.
    fun addListener(cb: (String) -> Unit) {
        listeners.add(cb)
    }

    // function:removeListener — unregisters a previously added callback. calls: nothing.
    fun removeListener(cb: (String) -> Unit) {
        listeners.remove(cb)
    }

    // function:addConnectionListener — fires on every alarmd connect/disconnect. calls: nothing.
    fun addConnectionListener(cb: (Boolean) -> Unit) {
        connectionListeners.add(cb)
    }

    // function:onAlarmMessage — called FROM native side (JNI) for every line
    // alarmd broadcasts. forwards to every registered listener. calls: listeners.
    @JvmStatic
    fun onAlarmMessage(line: String) {
        android.util.Log.d("AlarmSocketBridge", "onAlarmMessage: $line")
        for (cb in listeners) {
            try { cb(line) } catch (e: Throwable) {
                android.util.Log.e("AlarmSocketBridge", "listener failed: ${e.message}")
            }
        }
    }

    // function:onAlarmConnected — called FROM native side on connect.
    // forwards true to every connection listener. calls: connectionListeners.
    @JvmStatic
    fun onAlarmConnected() {
        android.util.Log.d("AlarmSocketBridge", "alarmd connected")
        for (cb in connectionListeners) {
            try { cb(true) } catch (e: Throwable) {
                android.util.Log.e("AlarmSocketBridge", "conn listener failed: ${e.message}")
            }
        }
    }

    // function:onAlarmDisconnected — called FROM native side on disconnect.
    // forwards false to every connection listener. calls: connectionListeners.
    @JvmStatic
    fun onAlarmDisconnected() {
        android.util.Log.d("AlarmSocketBridge", "alarmd disconnected")
        for (cb in connectionListeners) {
            try { cb(false) } catch (e: Throwable) {
                android.util.Log.e("AlarmSocketBridge", "conn listener failed: ${e.message}")
            }
        }
    }
}