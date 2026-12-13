// SoundEngineBridge.kt — thin JNI door to SoundEngine.so (vendored minimp3
// + AAudio). Kotlin callers pick a path and optional loop; native decodes
// mp3 to PCM and plays on the notification stream. No MediaCodec, no
// SoundPool, no GSI decoder. play() replaces any active sound.
// onFinished fires once from native when a non-loop sound ends naturally.
package device.admin

// object:SoundEngineBridge — load + wrap SoundEngine native entry points.
object SoundEngineBridge {

    init {
        System.load("/data/admin/lib64/libsoundengine.so")
    }

    // var:onFinished — one-shot listener for native's onPlaybackFinished, cleared right after it fires. 🔔
    @Volatile
    var onFinished: (() -> Unit)? = null

    // native:nativePlay — decode mp3 at path, open AAudio notification stream, start. replaces active sound.
    private external fun nativePlay(path: String, loop: Boolean)

    // native:nativeStop — request stop + close current stream, no-op if nothing playing.
    private external fun nativeStop()

    // function:play — public door. path must be an absolute file path. calls: nativePlay.
    fun play(path: String, loop: Boolean = false) = nativePlay(path, loop)

    // function:stop — public door. calls: nativeStop.
    fun stop() = nativeStop()

    // function:onPlaybackFinished — called from native watcher thread when a non-loop sound ends naturally. calls: onFinished.
    @JvmStatic
    fun onPlaybackFinished() {
        val cb = onFinished
        onFinished = null
        cb?.invoke()
    }
}