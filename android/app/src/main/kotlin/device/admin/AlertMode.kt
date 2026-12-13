// AlertMode.kt — find-your-phone scream. receives al:volume:seconds from PC.
// saves STREAM_NOTIFICATION + STREAM_RING volume + DND state, drops DND,
// sets both streams to target, plays random mp3 loop via SoundEngineBridge,
// sleeps seconds, stops, restores all 3. No SoundPool, no MediaCodec, no
// .info timing. 🚨
package device.admin

import android.media.AudioManager
import android.app.NotificationManager
import android.util.Log
import java.io.File

// object:AlertMode — singleton owning the scream lifecycle.
object AlertMode {

    private const val TAG = "AlertMode"

    // var:isScreaming — guard so two overlapping al signals don't double-scream 🔒
    @Volatile
    private var isScreaming = false

    // function:start — entry from ProtocolManager. saves notif+ring+DND, drops DND, sets both streams to targetVolume, plays loop for seconds, restores all. calls: SoundEngineBridge.
    fun start(targetVolume: Int, seconds: Int) {
        if (isScreaming) {
            Log.d(TAG, "already screaming, ignoring new al signal 🔇")
            return
        }
        val ctx = EngineBrain.appContext ?: MainActivity.instance ?: run {
            Log.e(TAG, "no context available 💀")
            return
        }

        Thread {
            isScreaming = true
            val audioManager = ctx.getSystemService(AudioManager::class.java)
            val notifManager = ctx.getSystemService(NotificationManager::class.java)

            val savedNotif = audioManager.getStreamVolume(AudioManager.STREAM_NOTIFICATION)
            val savedRing = audioManager.getStreamVolume(AudioManager.STREAM_RING)
            val savedFilter = notifManager.currentInterruptionFilter
            Log.d(TAG, "saved notif=$savedNotif ring=$savedRing filter=$savedFilter 💾")

            if (savedFilter != NotificationManager.INTERRUPTION_FILTER_ALL) {
                try {
                    notifManager.setInterruptionFilter(NotificationManager.INTERRUPTION_FILTER_ALL)
                    Log.d(TAG, "DND off 🔕")
                } catch (e: Exception) {
                    Log.e(TAG, "DND off failed: ${e.message}")
                }
            }

            val maxNotif = audioManager.getStreamMaxVolume(AudioManager.STREAM_NOTIFICATION)
            val maxRing = audioManager.getStreamMaxVolume(AudioManager.STREAM_RING)
            val notifVol = targetVolume.coerceIn(0, maxNotif)
            val ringVol = targetVolume.coerceIn(0, maxRing)
            audioManager.setStreamVolume(AudioManager.STREAM_NOTIFICATION, notifVol, 0)
            audioManager.setStreamVolume(AudioManager.STREAM_RING, ringVol, 0)
            Log.d(TAG, "notif -> $notifVol, ring -> $ringVol 🔊")

            try {
                val files = File("/data/admin/Sounds").listFiles { f -> f.name.endsWith(".mp3") }?.toList() ?: emptyList()
                if (files.isEmpty()) {
                    Log.e(TAG, "no mp3 in /data/admin/Sounds, skipping scream")
                } else {
                    val pick = files.random()
                    Log.d(TAG, "picked ${pick.name}, screaming ${seconds}s 📢")
                    SoundEngineBridge.play(pick.absolutePath, true)
                    Thread.sleep(seconds * 1000L)
                    SoundEngineBridge.stop()
                }
            } catch (e: Exception) {
                Log.e(TAG, "scream failed: ${e.message}")
            } finally {
                try { SoundEngineBridge.stop() } catch (_: Exception) {}
                audioManager.setStreamVolume(AudioManager.STREAM_NOTIFICATION, savedNotif, 0)
                audioManager.setStreamVolume(AudioManager.STREAM_RING, savedRing, 0)
                Log.d(TAG, "notif $savedNotif + ring $savedRing restored 🔉")
                if (savedFilter != NotificationManager.INTERRUPTION_FILTER_ALL) {
                    try {
                        notifManager.setInterruptionFilter(savedFilter)
                        Log.d(TAG, "DND restored 🔔")
                    } catch (e: Exception) {
                        Log.e(TAG, "DND restore failed: ${e.message}")
                    }
                }
                isScreaming = false
                Log.d(TAG, "alert done ✅")
            }
        }.start()
    }
}