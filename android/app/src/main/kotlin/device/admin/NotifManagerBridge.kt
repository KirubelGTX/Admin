// NotifManagerBridge.kt — thin JNI bridge to NotificationManager.cc.
// exposes sendNotification() which writes notification content into clip_stream,
// icon + optional image into video_stream via CASHMEM, then blasts cm:NT signal.
package device.admin

object NotifManagerBridge {

    init {
        System.load("/data/admin/lib64/libnotificationmanager.so")
    }

    // native:sendNotification — writes text into clip_stream, icon PNG + optional
    // image PNG into video_stream, blasts cm:NT signal via LocalBlaster.
    // calls: sendNotification in NotificationManager.cc.
    external fun sendNotification(
        text: String,
        appName: String,
        pkg: String,
        iconPng: ByteArray,
        imagePng: ByteArray?
    )

    // native:resetState — clears lastStrippedText, re-seeds from disk, zeroes
    // notification_in + notification_out blocks via CASHMEM. returns summary string.
    // calls: resetState in NotificationManager.cc.
    external fun resetState(): String

    // function:onNotifLog — called from C++ for status/debug lines (connect,
    // disconnect, mmap success, errors). posts straight to LogStore. 📦
    @JvmStatic
    fun onNotifLog(text: String) {
        android.util.Log.d("NotifManagerBridge", text)
        LogStore.push(text)
    }
}