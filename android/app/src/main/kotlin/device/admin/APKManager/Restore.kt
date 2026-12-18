// Restore.kt — restores one app's backup zip and streams the daemon output.
// Force-stops the app, reads its context from SeContext, then runs restore.
// Stops with "context failed" when the context is empty. Callbacks come back on main.
// Used by RestoreDialog.kt.

package device.admin

import android.os.Handler
import android.os.Looper

object Restore {
    // function:run — force-stops the app, gets its context, runs restore, posts each line and the end to main. calls: Shell.stream.
    fun run(pkg: String, apkPath: String, uid: Int, zipPath: String, onLine: (String) -> Unit, onDone: () -> Unit) {
        val main = Handler(Looper.getMainLooper())
        val found = mutableListOf<String>()
        Shell.stream("am force-stop '$pkg'", { }, {
            main.post { onLine("app stopped") }
            Shell.stream("/data/admin/bin/SeContext '$pkg' '$apkPath'", { found.add(it) }, {
                val context = found.firstOrNull { it.startsWith("u:r:") }
                if (context == null) {
                    main.post { onLine("context failed"); onDone() }
                } else {
                    main.post { onLine("context: $context") }
                    Shell.stream("/data/admin/bin/restore '$zipPath' '$context' $uid", { line -> main.post { onLine(line) } }, { main.post { onDone() } })
                }
            })
        })
    }
}