package device.admin

import android.os.Handler
import android.os.Looper

// Backup.kt — runs the backup daemon for one app and streams its output.
// Name = package name, args = the app's data paths, binary at /data/admin/bin/backup.
// Callbacks come back on the main thread.
// Used by BackupDialog.kt.
object Backup {
    // function:run — starts the backup daemon and posts each output line and the end to the main thread. calls: Shell.stream.
    fun run(pkg: String, paths: List<String>, onLine: (String) -> Unit, onDone: () -> Unit) {
        val main = Handler(Looper.getMainLooper())
        val args = paths.joinToString(" ") { "'$it'" }
        Shell.stream("/data/admin/bin/backup '$pkg' $args", { line -> main.post { onLine(line) } }, { main.post { onDone() } })
    }
}