// VolumeController.kt — logic for volume, DND, and vibration control.
// Talks to AudioManager for STREAM_MUSIC volume get/set.
// Talks to NotificationManager for DND get/set.
// Talks to Vibrator for timed vibration. No MethodChannel, no Flutter.
package device.admin

import android.content.Context
import android.media.AudioManager
import android.app.NotificationManager
import android.os.Build
import android.os.VibrationEffect
import android.os.Vibrator

// object:VolumeController — handles volume, DND, and vibration via Android system services.
object VolumeController {

    // function:ctx — grabs context from MainActivity singleton. calls: MainActivity.instance.
    private fun ctx(): Context = MainActivity.instance!!.applicationContext

    // function:audioManager — returns system AudioManager. calls: ctx.getSystemService.
    private fun audioManager(): AudioManager =
        ctx().getSystemService(Context.AUDIO_SERVICE) as AudioManager

    // function:notifManager — returns system NotificationManager. calls: ctx.getSystemService.
    private fun notifManager(): NotificationManager =
        ctx().getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager

    // function:getVolume — returns current STREAM_MUSIC volume. calls: audioManager.getStreamVolume.
    fun getVolume(): Int = audioManager().getStreamVolume(AudioManager.STREAM_MUSIC)

    // function:getMaxVolume — returns max STREAM_MUSIC volume. calls: audioManager.getStreamMaxVolume.
    fun getMaxVolume(): Int = audioManager().getStreamMaxVolume(AudioManager.STREAM_MUSIC)

    // function:setVolume — sets STREAM_MUSIC to given level silently. calls: audioManager.setStreamVolume.
    fun setVolume(vol: Int) {
        audioManager().setStreamVolume(AudioManager.STREAM_MUSIC, vol, 0)
        LogStore.push("VolumeController: set volume to $vol")
    }

    // function:getDnd — returns true if DND is active (INTERRUPTION_FILTER_NONE). calls: notifManager.currentInterruptionFilter.
    fun getDnd(): Boolean =
        notifManager().currentInterruptionFilter == NotificationManager.INTERRUPTION_FILTER_NONE

    // function:setDnd — sets DND on or off via NotificationManager. calls: notifManager.setInterruptionFilter.
    fun setDnd(enabled: Boolean) {
        val filter = if (enabled)
            NotificationManager.INTERRUPTION_FILTER_NONE
        else
            NotificationManager.INTERRUPTION_FILTER_ALL
        notifManager().setInterruptionFilter(filter)
        LogStore.push("VolumeController: DND set to $enabled")
    }

    // function:vibrate — vibrates device for given seconds (decimals ok). calls: Vibrator.vibrate.
    fun vibrate(seconds: Double) {
        val ms = (seconds * 1000).toLong().coerceAtLeast(1L)
        val vib = ctx().getSystemService(Context.VIBRATOR_SERVICE) as Vibrator
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            vib.vibrate(VibrationEffect.createOneShot(ms, VibrationEffect.DEFAULT_AMPLITUDE))
        } else {
            @Suppress("DEPRECATION")
            vib.vibrate(ms)
        }
        LogStore.push("VolumeController: vibrate ${ms}ms")
    }
}