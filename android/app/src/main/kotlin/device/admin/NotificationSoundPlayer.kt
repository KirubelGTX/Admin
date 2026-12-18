// NotificationSoundPlayer.kt — plays a random mp3 from /data/admin/Sounds
// on every notification, via SoundEngineBridge (vendored minimp3 + AAudio
// notification stream). No SoundPool, no MediaCodec, no GSI decoder.
// silent — never throws, never blocks caller. 🔊
package device.admin

import android.content.Context
import java.io.File

// object:NotificationSoundPlayer — owns random-pick + play of notif sounds.
object NotificationSoundPlayer {

    // soundFiles — cached list of mp3 files, loaded once on first play. 📂
    @Volatile
    private var soundFiles: List<File>? = null

    // function:files — returns cached mp3 list, loading on first call. calls: File.listFiles.
    private fun files(): List<File> {
        soundFiles?.let { return it }
        val list = File("/data/admin/Sounds").listFiles { f -> f.name.endsWith(".mp3") }?.toList() ?: emptyList()
        soundFiles = list
        return list
    }

    // function:play — picks a random mp3 and plays one-shot via SoundEngineBridge. calls: files, SoundEngineBridge.play.
    fun play(ctx: Context) {
        val list = files()
        if (list.isEmpty()) return
        SoundEngineBridge.play(list.random().absolutePath, false)
    }
}