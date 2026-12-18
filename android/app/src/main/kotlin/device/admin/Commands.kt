// Commands.kt — default fire-and-forget command executor for the admin app.
// Scans /data/admin/Commands/ recursively for every *.sh file, sorted
// alphabetically, and launches each one detached (nohup sh '...' &) via
// Shell.cmd so the app never waits for it to finish. 100ms gap between
// launches so almighty's CMD queue never floods. Files are never touched,
// never deleted, never moved — pure fire-and-forget. Runs on its own thread
// so EngineBrain startup is never blocked. If folder missing → silent skip.
package device.admin

// object:Commands — fire-and-forget *.sh launcher, owned by EngineBrain at app boot.
object Commands {

    // function:init — spawns one bg thread that scans + launches every *.sh detached. calls: launcherLoop.
    fun init() {
        Thread { launcherLoop() }.start()
    }

    // function:launcherLoop — finds all *.sh recursively (sorted), launches each detached, 100ms gap. calls: Shell.cmd.
    private fun launcherLoop() {
        try {
            val find = Shell.cmd("find /data/admin/Commands -type f -name '*.sh' 2>/dev/null | sort").exec()
            for (line in find.out) {
                val path = line.trim()
                if (path.isEmpty()) continue
                Shell.cmd("nohup sh '$path' >/dev/null 2>&1 &").exec()
                Thread.sleep(100)
            }
        } catch (_: Throwable) {}
    }
}