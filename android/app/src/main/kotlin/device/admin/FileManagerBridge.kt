// FileManagerBridge.kt — thin bridge to FileManagerSocket.cc (JNI). Owns the
// one raw unix socket connection to FileManager.cc's command socket. One
// request at a time, no request IDs — a single pending callback slot.
// Called from ProtocolManager.kt's handleFl(). Every step is logged to
// LogStore so nothing here is hidden (R12). 🧠
package device.admin

// object:FileManagerBridge — singleton owning the FileManagerSocket.cc connection
// and the single pending request callback. calls: native JNI functions, LogStore.push.
object FileManagerBridge {

    init {
        System.load("/data/admin/lib64/libfilemanager.so")
    }

    // native:nativeConnect — connects to /data/admin/FileManager/command, starts
    // a receive thread if connected. returns true if connected (or already was).
    private external fun nativeConnect(): Boolean

    // native:nativeSendRequest — writes the raw path bytes to the command fd.
    // if fd is dead, tries one reconnect + retry.
    private external fun nativeSendRequest(data: ByteArray): Boolean

    // var:pendingCallback — the ONE callback waiting for the next listing to
    // arrive. null when no request is in flight. 🔒
    @Volatile
    private var pendingCallback: ((String) -> Unit)? = null

    // function:request — public door. connects if needed, stores the callback,
    // sends the path, logs every step. calls: nativeConnect, nativeSendRequest, LogStore.push.
    fun request(path: String, callback: (String) -> Unit) {
        EngineBrain.postLogUpdate("📂 FileManager request → $path")

        val connected = nativeConnect()
        if (!connected) {
            EngineBrain.postLogUpdate("❌ FileManager connect failed for request: $path")
            callback("[]")
            return
        }

        pendingCallback = callback

        val ok = nativeSendRequest(path.toByteArray(Charsets.UTF_8))
        if (!ok) {
            EngineBrain.postLogUpdate("❌ FileManager send failed for request: $path")
            pendingCallback = null
            callback("[]")
        }
    }

    // function:onListingReceived — called FROM native side (JNI) whenever the
    // listing arrives. fires and clears the pending callback, logs the result.
    // calls: LogStore.push.
    @JvmStatic
    fun onListingReceived(text: String) {
        EngineBrain.postLogUpdate("📂 FileManager response ← $text")
        val cb = pendingCallback
        pendingCallback = null
        cb?.invoke(text)
    }

    // function:onFileManagerLog — called FROM native side (JNI) for status/retry/debug
    // lines (connect, disconnect, retry outcomes). forwards to EngineBrain.postLogUpdate.
    // calls: EngineBrain.postLogUpdate.
    @JvmStatic
    fun onFileManagerLog(text: String) {
        EngineBrain.postLogUpdate("📂 FileManager: $text")
    }
}