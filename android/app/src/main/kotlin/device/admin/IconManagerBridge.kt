// IconManagerBridge.kt — Kotlin side of IconManager JNI bridge.
// exposes sendIcon(bytes) which writes PNG bytes into icon_stream via
// CASHMEM and knocks LocalBlaster, all from C++. returns the frameId
// so FocusTracker can embed it in the cm:AC protocol message. 🖼️
package device.admin

object IconManagerBridge {

    init {
        System.load("/data/admin/lib64/libiconmanager.so")
    }

    // native:sendIcon — writes [4-byte frameId][raw PNG bytes] into icon_stream
    // via CASHMEM and sends STREAM_SEND icon to LocalBlaster. returns the
    // frameId used, or 0 on failure. calls: send_icon_frame in IconManager.cc.
    external fun sendIcon(png: ByteArray): Int

    // sendIconWithRetry — calls sendIcon, if it returns 0 retries every 3s on a background thread.
    fun sendIconWithRetry(png: ByteArray, onSuccess: (Int) -> Unit) {
        val frameId = sendIcon(png)
        if (frameId != 0) { onSuccess(frameId); return }
        Thread {
            while (true) {
                Thread.sleep(3000)
                val id = sendIcon(png)
                if (id != 0) { onSuccess(id); return@Thread }
            }
        }.start()
    }

    // function:onIconLog — called from C++ for status/debug lines (connect,
    // disconnect, mmap success, errors). posts straight to LogStore. 📦
    @JvmStatic
    fun onIconLog(text: String) {
        android.util.Log.d("IconManagerBridge", text)
        LogStore.push(text)
    }
}