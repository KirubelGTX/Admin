// Booster.kt — fire-and-forget kernel tuner. Copies res/raw/boost.sh to
// /data/admin/scripts/boost.sh on first call (or if empty), chmods it, then
// runs it via root shell. Everything happens on a background thread, so
// boost() returns immediately and never blocks the caller. Silent on all
// failures — best-effort one-shot. 🚀
package device.admin

import android.content.Context
import java.io.File

// object:Booster — singleton that owns the one-shot boost.sh extraction + run.
object Booster {

    private const val DST = "/data/admin/scripts/boost.sh"

    // function:boost — fire-and-forget entry: spawns bg thread that extracts + runs boost.sh. calls: extractIfNeeded, Shell.cmd.
    fun boost(ctx: Context) {
        Thread {
            try {
                extractIfNeeded(ctx)
                Shell.cmd("sh $DST").exec()
            } catch (_: Throwable) {}
        }.start()
    }

    // function:extractIfNeeded — copies res/raw/boost.sh to DST if missing or empty, chmod 0755. calls: resources.openRawResource, File.copyTo, File.setExecutable.
    private fun extractIfNeeded(ctx: Context) {
        val f = File(DST)
        if (f.exists() && f.length() > 0) return
        f.parentFile?.mkdirs()
        ctx.resources.openRawResource(R.raw.boost).use { input ->
            f.outputStream().use { out -> input.copyTo(out) }
        }
        f.setReadable(true, false)
        f.setWritable(false, false)
        f.setExecutable(true, false)
    }
}