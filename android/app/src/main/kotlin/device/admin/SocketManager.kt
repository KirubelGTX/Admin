package device.admin

// SocketManager.kt — bridge between SocketManager.cc and the rest of Kotlin.
// loads the native lib, starts the unix socket loop at /data/admin/mainsocket,
// exposes send() so any Kotlin file can blast data to all connected clients,
// and receives incoming data from CC via onDataReceived → pushes to EngineBrain
// so the activity page shows everything. 🧠
// function:start — public door. called once from EngineBrain.init(). spins up
// the native socket loop. calls: nativeStart.
// function:send — blasts text to all connected clients via native. calls: nativeSend.
// function:onDataReceived — called FROM cc via JNI on every incoming payload.
// forwards to EngineBrain.postLogUpdate so activity page sees it. calls: EngineBrain.postLogUpdate.
object SocketManager {
    private const val TAG = "SocketManager"

    // native:nativeStart — creates /data/admin/mainsocket and runs select() loop forever.
    private external fun nativeStart()

    // native:nativeSend — blasts a string to every connected client right now.
    private external fun nativeSend(text: String)

    // var:started — makes sure we only start the socket loop once.
    @Volatile
    private var started = false

    // function:start — public door called once from EngineBrain.init().
    // loads native lib then spins up the socket loop. calls: nativeStart.
    fun start() {
        if (started) return
        started = true
        System.load("/data/admin/lib64/libsocketmanager.so")
        android.util.Log.d(TAG, "lib loaded, starting nativeStart thread 🔥")
        Thread { nativeStart() }.start()
    }

    // function:send — blasts text to all clients connected to mainsocket.
    // calls: nativeSend.
    fun send(text: String) {
        try { nativeSend(text) } catch (e: Throwable) {
            android.util.Log.e("SocketManager", "send failed: ${e.message}")
        }
    }

    // function:onDataReceived — called FROM SocketManager.cc via JNI whenever
    // a payload arrives. pushes to EngineBrain so activity page sees it. calls: EngineBrain.postLogUpdate.
    @JvmStatic
    fun onDataReceived(text: String) {
        android.util.Log.d(TAG, "onDataReceived called: $text 📡")
        EngineBrain.postLogUpdate("mainsocket:$text")

    }

    // function:onHoldCurrent — called FROM SocketManager.cc on HOLD CURRENT. hands to APKManager. calls: APKManager.onHoldCurrent.
    @JvmStatic
    fun onHoldCurrent() = Focus.onHoldCurrent()

    // function:getFocusedAppInfo — called FROM SocketManager.cc on FAPP. returns "name:pkg:uid" or "noapp". calls: APKManager.getFocusedAppInfo.
    @JvmStatic
    fun getFocusedAppInfo(): String = Focus.getFocusedAppInfo()
}
