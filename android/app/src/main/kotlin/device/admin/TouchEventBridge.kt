// TouchEventBridge.kt — Kotlin side of TouchSocket.cc JNI bridge. Loads native
// library at class init. Exposes send(cmd) which forwards one emul command line
// to TouchServer's persistent socket via native. Replaces the old per-command
// LocalSocket path in ProtocolManager.kt so 1000 emul/s never allocates.
// Initialized once by EngineBrain at app start. No state kept here. calls: nativeSend.
package device.admin

// object:TouchEventBridge — singleton JNI bridge, forwards emul commands to persistent TouchServer socket. calls: nativeSend.
object TouchEventBridge {

    init {
        System.load("/data/admin/lib64/libtouchsocket.so")
    }

    // native:nativeSend — writes one emul command line to TouchServer persistent socket. returns true on success.
    private external fun nativeSend(cmd: String): Boolean

    // function:start — public init door, touches the object to trigger System.loadLibrary + JNI_OnLoad. calls: nothing.
    fun start() {
        android.util.Log.d("TouchEventBridge", "initialized")
    }

    // function:send — forwards one emul command line to TouchServer. returns true on success. calls: nativeSend.
    fun send(cmd: String): Boolean = nativeSend(cmd)

    // function:onTouchLog — called FROM native side (JNI) ONLY on connection state
    // changes (connected / disconnected). NOT per-emul event, to avoid Activity spam.
    // calls: EngineBrain.postLogUpdate.
    @JvmStatic
    fun onTouchLog(text: String) {
        EngineBrain.postLogUpdate("👆 TouchEventBridge: $text")
    }
}