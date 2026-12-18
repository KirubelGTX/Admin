// SOCTweaker.kt — owns ALL soc-level tweaks for the admin app.
// Runs PPM, Governor, GPU DVFS, and VCORE/DRAM tweaks entirely via
// .sh scripts staged in /data/admin/scripts (root shell, Shell.cmd).
// Exposes a live snapshot combining governor + PPM + GPU DVFS state.
// All functions called from MainActivity via device.admin/soc channel.
// No UI here — pure logic. calls: Shell.cmd throughout.
package device.admin



// function:logSoc — pushes the executed command + its output (or error) to LogStore so Activity page shows everything. calls: LogStore.push.
private fun logSoc(cmd: String, output: String) {
    LogStore.push("🔧 SOC CMD: $cmd\n📤 OUTPUT: $output")
}

// object:SOCTweaker — singleton that owns all sysfs read/write ops for the SOC page.
// calls: Shell.cmd for every node write and read.
object SOCTweaker {

    // ─────────────────────────────────────────────
    // 🧠 CPU / PPM
    // ─────────────────────────────────────────────

    // function:setPpmEnabled — runs ppm_toggle.sh as root to flip PPM on/off. when turning OFF, fires the command 3 times with 1s sleep between each (some kernels don't accept it on first try), returns confirmed clean value from the LAST run. calls: Shell.cmd.
    fun setPpmEnabled(enabled: Boolean): String {
        val arg = if (enabled) "on" else "off"
        val cmd = "sh /data/admin/scripts/ppm_toggle.sh $arg"
        val runs = if (enabled) 1 else 3
        var out = "unavailable"
        try {
            for (i in 1..runs) {
                val r = Shell.cmd(cmd).exec()
                out = r.out.joinToString("\n").trim().ifEmpty { "unavailable" }
                logSoc("$cmd (attempt $i/$runs)", out)
                if (i < runs) Thread.sleep(1)
            }
        } catch (e: Exception) {
            logSoc(cmd, "❌ EXCEPTION: ${e.message}")
            out = "unavailable"
        }
        return out
    }

    // function:getPpmEnabled — runs ppm_toggle.sh status as root, returns confirmed clean value. calls: Shell.cmd.
    fun getPpmEnabled(): String {
        val cmd = "/data/admin/scripts/ppm_toggle.sh status"
        return try {
            val r = Shell.cmd(cmd).exec()
            val out = r.out.joinToString("\n").trim().ifEmpty { "unavailable" }
            logSoc(cmd, out)
            out
        } catch (e: Exception) {
            logSoc(cmd, "❌ EXCEPTION: ${e.message}")
            "unavailable"
        }
    }

    // function:setGovernor — runs governor_tool.sh as root to set governor across all 8 cores. fires the command 3 times with 1s sleep between each (matches PPM retry pattern for stubborn kernels), returns confirmed clean value from the LAST run. calls: Shell.cmd.
    fun setGovernor(governor: String): String {
        val cmd = "/data/admin/scripts/governor_tool.sh $governor"
        var out = "unavailable"
        try {
            for (i in 1..3) {
                val r = Shell.cmd(cmd).exec()
                out = r.out.joinToString("\n").trim().ifEmpty { "unavailable" }
                logSoc("$cmd (attempt $i/3)", out)
                if (i < 3) Thread.sleep(1)
            }
        } catch (e: Exception) {
            logSoc(cmd, "❌ EXCEPTION: ${e.message}")
            out = "unavailable"
        }
        return out
    }

    // function:getGovernor — runs governor_tool.sh status as root, returns cpu0's confirmed governor value. calls: Shell.cmd.
    fun getGovernor(): String {
        val cmd = "/data/admin/scripts/governor_tool.sh status"
        return try {
            val r = Shell.cmd(cmd).exec()
            val out = r.out.joinToString("\n").trim().ifEmpty { "unavailable" }
            logSoc(cmd, out)
            out
        } catch (e: Exception) {
            logSoc(cmd, "❌ EXCEPTION: ${e.message}")
            "unavailable"
        }
    }

    // ─────────────────────────────────────────────
    // 🎮 GPU / Mali-G52 / gpufreq / GED
    // ─────────────────────────────────────────────

    // function:forceGpuMax — runs gpu_control.sh max as root to lock GPU to 1000MHz. fires 3 times with 1ms sleep between each (matches PPM/Governor retry pattern), returns confirmed output from the LAST run. calls: Shell.cmd.
    fun forceGpuMax(): String {
        val cmd = "sh /data/admin/scripts/gpu_control.sh max"
        var out = "unavailable"
        try {
            for (i in 1..3) {
                val r = Shell.cmd(cmd).exec()
                out = r.out.joinToString("\n").trim().ifEmpty { "unavailable" }
                logSoc("$cmd (attempt $i/3)", out)
                if (i < 3) Thread.sleep(1)
            }
        } catch (e: Exception) {
            logSoc(cmd, "❌ EXCEPTION: ${e.message}")
            out = "unavailable"
        }
        return out
    }

    // function:unlockGpuFreq — runs gpu_control.sh unlock as root to release GPU frequency lock. fires 3 times with 1ms sleep between each, returns confirmed output from the LAST run. calls: Shell.cmd.
    fun unlockGpuFreq(): String {
        val cmd = "sh /data/admin/scripts/gpu_control.sh unlock"
        var out = "unavailable"
        try {
            for (i in 1..3) {
                val r = Shell.cmd(cmd).exec()
                out = r.out.joinToString("\n").trim().ifEmpty { "unavailable" }
                logSoc("$cmd (attempt $i/3)", out)
                if (i < 3) Thread.sleep(1)
            }
        } catch (e: Exception) {
            logSoc(cmd, "❌ EXCEPTION: ${e.message}")
            out = "unavailable"
        }
        return out
    }

    // function:setGpuDvfs — runs gpu_control.sh on/off as root to toggle Mali GPU DVFS auto-scaling. fires 3 times with 1ms sleep between each, returns confirmed output from the LAST run. calls: Shell.cmd.
    fun setGpuDvfs(enabled: Boolean): String {
        val arg = if (enabled) "on" else "off"
        val cmd = "sh /data/admin/scripts/gpu_control.sh $arg"
        var out = "unavailable"
        try {
            for (i in 1..3) {
                val r = Shell.cmd(cmd).exec()
                out = r.out.joinToString("\n").trim().ifEmpty { "unavailable" }
                logSoc("$cmd (attempt $i/3)", out)
                if (i < 3) Thread.sleep(1)
            }
        } catch (e: Exception) {
            logSoc(cmd, "❌ EXCEPTION: ${e.message}")
            out = "unavailable"
        }
        return out
    }

    // function:getGpuDvfs — runs gpu_control.sh status as root, returns confirmed DVFS enabled state. calls: Shell.cmd.
    fun getGpuDvfs(): String {
        val cmd = "sh /data/admin/scripts/gpu_control.sh status"
        return try {
            val r = Shell.cmd(cmd).exec()
            val out = r.out.joinToString("\n").trim().ifEmpty { "unavailable" }
            logSoc(cmd, out)
            out
        } catch (e: Exception) {
            logSoc(cmd, "❌ EXCEPTION: ${e.message}")
            "unavailable"
        }
    }

    // function:getGpuFreqLive — reads current GPU DVFS state via gpu_control.sh. calls: getGpuDvfs.
    fun getGpuFreqLive(): Map<String, String> {
        val dvfs = getGpuDvfs()
        return mapOf("dvfs_enabled" to dvfs)
    }

    // ─────────────────────────────────────────────
    // 💾 DRAM / DVFSRC
    // ─────────────────────────────────────────────

    // function:forceVcoreOpp — forces DRAM/VCORE via vcore_opp.sh script. opp<=0 means max perf, opp>=15 means max battery. fires the script 3 times with 1ms sleep between each (matches PPM/Governor retry pattern), returns true if the last run succeeded. calls: Shell.cmd.
    fun forceVcoreOpp(opp: Int): Boolean {
        val arg = if (opp <= 0) "max" else "battery"
        val cmd = "sh /data/admin/scripts/vcore_opp.sh $arg"
        var success = false
        try {
            for (i in 1..3) {
                val r = Shell.cmd(cmd).exec()
                val out = (r.out + r.err).joinToString("\n").ifEmpty { "[no output]" }
                logSoc("$cmd (attempt $i/3)", out)
                success = r.isSuccess
                if (i < 3) Thread.sleep(1)
            }
        } catch (e: Exception) {
            logSoc(cmd, "❌ EXCEPTION: ${e.message}")
            success = false
        }
        return success
    }

    // function:getVcoreStatus — runs vcore_opp.sh status as root, returns raw confirmed dump. calls: Shell.cmd.
    fun getVcoreStatus(): String {
        val cmd = "sh /data/admin/scripts/vcore_opp.sh status"
        return try {
            val r = Shell.cmd(cmd).exec()
            val out = r.out.joinToString("\n").trim().ifEmpty { "unavailable" }
            logSoc(cmd, out)
            out
        } catch (e: Exception) {
            logSoc(cmd, "❌ EXCEPTION: ${e.message}")
            "unavailable"
        }
    }

    // ─────────────────────────────────────────────
    // 📸 LIVE SNAPSHOT (all categories in one call)
    // ─────────────────────────────────────────────

    // function:getFullSnapshot — reads all live SOC values in one shot for the UI dashboard. calls: getGovernor, getGpuFreqLive, getPpmEnabled.
    fun getFullSnapshot(): Map<String, Any> {
        val governor = getGovernor()
        val gpu      = getGpuFreqLive()
        val ppm      = getPpmEnabled()

        return mapOf(
            "governor"     to governor,
            "gpu"          to gpu,
            "ppm_enabled"  to ppm
        )
    }

    }