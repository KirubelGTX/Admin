// Daemons.kt — Daemons page backend. Reads /data/admin/daemons/Daemons.list,
// parses every name="..." field, exposes them to Dart. Start/stop/restart
// forward to almighty via Shell.start/stop/restart helpers (almighty already
// handles START/STOP/RESTART <name>). All ops run on background threads with
// callbacks on the main thread. No native code touched. 🧠
package device.admin



// object:Daemons — singleton owning daemon list read + start/stop/restart.
object Daemons {

    private const val LIST_PATH = "/data/admin/daemons/Daemons.list"

    // function:parseNames — reads Daemons.list via Shell, extracts name="..." per line. calls: Shell.cmd.
    fun parseNames(): List<String> {
        val r = Shell.cmd("cat $LIST_PATH").exec()
        val names = mutableListOf<String>()
        for (line in r.out) {
            val t = line.trim()
            if (t.isEmpty() || t.startsWith("#")) continue
            val match = Regex("name=\"([^\"]+)\"").find(t) ?: continue
            names.add(match.groupValues[1])
        }
        return names
    }

    // function:startDaemon — runs Shell.start(name), returns joined reply. calls: Shell.start.
    fun startDaemon(name: String): String {
        val r = Shell.start(name).exec()
        return r.out.joinToString(" ").trim().ifEmpty { "(no reply)" }
    }

    // function:stopDaemon — runs Shell.stop(name), returns joined reply. calls: Shell.stop.
    fun stopDaemon(name: String): String {
        val r = Shell.stop(name).exec()
        return r.out.joinToString(" ").trim().ifEmpty { "(no reply)" }
    }

    // function:restartDaemon — runs Shell.restart(name), returns joined reply. calls: Shell.restart.
    fun restartDaemon(name: String): String {
        val r = Shell.restart(name).exec()
        return r.out.joinToString(" ").trim().ifEmpty { "(no reply)" }
    }


}