// DaemonSocket.kt — bridge only. All real unix domain socket connect/send/
// receive logic now lives in native DaemonSocketManager.cc (JNI). Every other
// Kotlin file still calls DaemonSocket.sendMessage()/sendCommand() exactly
// like before — internally those just forward to native. When the daemon
// sends something back, native calls onDataReceived() here, and we relay it
// onward via EngineBrain.postLogUpdate, same as before.
package device.admin

import android.util.Log

// object:DaemonSocket — bridge singleton. loads native lib, exposes the same
// public functions as before, forwards everything to DaemonSocketManager.cc.
// calls: native JNI functions, EngineBrain.postLogUpdate.
object DaemonSocket {
    private const val TAG = "DaemonSocket"
    private const val MAX_BYTES = 1400 // hardware limitation, matches every old write-path

    init {
        System.load("/data/admin/lib64/libdaemonsocketmanager.so")
    }

    // native:nativeWaitForSockets — checks /data/admin/LocalBlaster/ for both
    // "command" and "message" entries via opendir/readdir, retries up to 5x.
    private external fun nativeWaitForSockets(): Boolean

    // native:nativeConnectAll — opens real POSIX sockets to both paths.
    private external fun nativeConnectAll(): Boolean

    // native:nativeIsConnected — reports whether both fds are currently live.
    private external fun nativeIsConnected(): Boolean

    // native:nativeSendMessage — writes framed bytes to the message socket fd.
    private external fun nativeSendMessage(data: ByteArray): Boolean

    // native:nativeSendCommand — writes framed bytes to the command socket fd.
    private external fun nativeSendCommand(data: ByteArray): Boolean

    // function:waitForSockets — public entry, called from UniversalM instead of
    // the old File().exists() check. calls: nativeWaitForSockets.
    fun waitForSockets(): Boolean = nativeWaitForSockets()

    // function:connectAll — opens persistent connections to BOTH sockets via
    // native. calls: nativeConnectAll.
    fun connectAll(): Boolean = nativeConnectAll()

    // function:isConnected — reports whether BOTH sockets are currently
    // connected. calls: nativeIsConnected.
    fun isConnected(): Boolean = nativeIsConnected()

    // function:truncateToMaxBytes — caps a string to MAX_BYTES, cutting at the
    // last valid UTF-8 boundary so we never split a multi-byte character.
    // calls: nothing. (unchanged from before, stays in Kotlin)
    private fun truncateToMaxBytes(text: String): String {
        val bytes = text.toByteArray(Charsets.UTF_8)
        if (bytes.size <= MAX_BYTES) return text
        var cut = MAX_BYTES
        while (cut > 0 && (bytes[cut].toInt() and 0xC0) == 0x80) cut--
        if (cut <= 0) cut = MAX_BYTES
        return String(bytes, 0, cut, Charsets.UTF_8)
    }

    // function:sendMessage — truncates payload, forwards bytes to native
    // message socket. calls: truncateToMaxBytes, nativeSendMessage.
    fun sendMessage(payload: String): Boolean {
        val truncated = truncateToMaxBytes(payload)
        val bytes = truncated.toByteArray(Charsets.UTF_8)
        val ok = nativeSendMessage(bytes)
        Log.d(TAG, "sendMessage ${if (ok) "ok" else "FAILED"} (${bytes.size} bytes)")
        return ok
    }

    // function:sendCommand — truncates payload, forwards bytes to native
    // command socket. calls: truncateToMaxBytes, nativeSendCommand.
    fun sendCommand(payload: String): Boolean {
        val truncated = truncateToMaxBytes(payload)
        val bytes = truncated.toByteArray(Charsets.UTF_8)
        val ok = nativeSendCommand(bytes)
        Log.d(TAG, "sendCommand ${if (ok) "ok" else "FAILED"} (${bytes.size} bytes)")
        return ok
    }

    // function:onDataReceived — called FROM native side (JNI) whenever a full
    // frame arrives on either socket. relays it onward exactly like the old
    // receive loop did. calls: EngineBrain.postLogUpdate.
    @JvmStatic
    fun onDataReceived(text: String, isCommand: Boolean) {
        val label = if (isCommand) "command" else "message"
        Log.d(TAG, "$label received ${text.length} chars")
        EngineBrain.postLogUpdate(text)
    }
}