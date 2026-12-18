// BDLock.kt — dormant Wi-Fi band-lock controller. NOT booted by EngineBrain.
// Locks the CURRENTLY CONNECTED network (by its wpa_supplicant network ID) to
// 2.4GHz only, 5GHz only, or free, by rewriting that network's freq_list via
// wpa_cli. Exposes MethodChannel device.admin/bdlock with getInfo / setBand.
// Registered from MainActivity.configureFlutterEngine. No daemon, no kernel.
package device.admin



// object:BDLock — dormant per-network band-lock controller (2.4 / 5 / free).
object BDLock {
    private const val CHANNEL = "device.admin/bdlock"
    private const val FREQ_24 = "2412 2417 2422 2427 2432 2437 2442 2447 2452 2457 2462 2467 2472"
    private const val FREQ_5  = "5180 5200 5220 5240 5260 5280 5300 5320 5500 5520 5540 5560 5580 5600 5620 5640 5660 5680 5700 5745 5765 5785 5805 5825"
    private const val CREDS_FILE = "/data/admin/Configurations/Main/wifi_creds.txt"

    // function:currentNetworkId — parses "N  SSID  any  [CURRENT]" line, returns N or -1. calls: Shell.cmd.
    private fun currentNetworkId(): Int {
        val r = Shell.cmd("wpa_cli -i wlan0 list_networks").exec()
        for (line in r.out) {
            if (!line.contains("[CURRENT]")) continue
            val first = line.trim().split(Regex("\\s+")).firstOrNull() ?: continue
            return first.toIntOrNull() ?: -1
        }
        return -1
    }

    // function:currentSsid — parses ssid= from wpa_cli status, returns string or "". calls: Shell.cmd.
    private fun currentSsid(): String {
        val r = Shell.cmd("wpa_cli -i wlan0 status").exec()
        for (line in r.out) if (line.startsWith("ssid=")) return line.removePrefix("ssid=").trim()
        return ""
    }

    // function:currentFreq — parses freq= from wpa_cli status, returns int or 0. calls: Shell.cmd.
    private fun currentFreq(): Int {
        val r = Shell.cmd("wpa_cli -i wlan0 status").exec()
        for (line in r.out) if (line.startsWith("freq=")) return line.removePrefix("freq=").trim().toIntOrNull() ?: 0
        return 0
    }

    // function:readProcMode — reads /proc/bandlock "mode=N" line, maps to "2.4"/"5"/"free". calls: Shell.cmd.
    private fun readProcMode(): String {
        val r = Shell.cmd("cat /proc/bandlock").exec()
        val line = r.out.joinToString(" ").trim()
        val m = Regex("mode=(\\d)").find(line)?.groupValues?.get(1)?.toIntOrNull() ?: 0
        return when (m) {
            1 -> "2.4"
            2 -> "5"
            else -> "free"
        }
    }

    // function:getInfo — returns map {ssid, networkId, band, freq, mode, connected}. calls: currentNetworkId, currentSsid, currentFreq, readProcMode, wpaState.
    internal fun getInfo(): Map<String, Any> {
        val id = currentNetworkId()
        val ssid = currentSsid()
        val freq = currentFreq()
        val band = when {
            freq in 2400..2500 -> "2.4GHz"
            freq in 5000..5900 -> "5GHz"
            else -> "—"
        }
        return mapOf(
            "ssid"       to ssid,
            "networkId"  to id,
            "band"       to band,
            "freq"       to freq,
            "freqList"   to "",
            "mode"       to readProcMode(),
            "connected"  to (wpaState() == "COMPLETED")
        )
    }

    // function:setBand — writes mode to /proc/bandlock, scans, reassociates. calls: Shell.cmd.
    internal fun setBand(mode: String): Boolean {
        val m = when (mode) {
            "2.4"  -> 1
            "5"    -> 2
            "free" -> 0
            else -> return false
        }
        Shell.cmd("echo $m > /proc/bandlock").exec()
        Shell.cmd("wpa_cli -i wlan0 scan").exec()
        Thread.sleep(3000)
        Shell.cmd("wpa_cli -i wlan0 reassociate").exec()
        return true
    }

    // function:wpaState — returns wpa_state value from status, "" on fail. calls: Shell.cmd.
    private fun wpaState(): String {
        val r = Shell.cmd("wpa_cli -i wlan0 status").exec()
        for (line in r.out) if (line.startsWith("wpa_state=")) return line.removePrefix("wpa_state=").trim()
        return ""
    }

    // function:disconnectNetwork — runs wpa_cli disconnect, true on OK. calls: Shell.cmd.
    internal fun disconnectNetwork(): Boolean {
        val r = Shell.cmd("wpa_cli -i wlan0 disconnect").exec()
        return r.out.any { it.trim() == "OK" }
    }

    // function:scanSsids — scan, sleep 3s, parse scan_results into deduped SSIDs. calls: Shell.cmd.
    internal fun scanSsids(): List<String> {
        Shell.cmd("wpa_cli -i wlan0 scan").exec()
        Thread.sleep(3000)
        val r = Shell.cmd("wpa_cli -i wlan0 scan_results").exec()
        val set = mutableSetOf<String>()
        for (line in r.out.drop(1)) {
            val trimmed = line.trimEnd()
            val lastBracket = trimmed.lastIndexOf(']')
            if (lastBracket < 0) continue
            val name = trimmed.substring(lastBracket + 1).trim()
            if (name.isEmpty() || name.startsWith("\\x")) continue
            set.add(name)
        }
        return set.sorted()
    }

    // function:savePassword — upserts ssid<TAB>password in CREDS_FILE, chmod 600. calls: File, Shell.cmd.
    private fun savePassword(ssid: String, pass: String) {
        val f = java.io.File(CREDS_FILE)
        f.parentFile?.mkdirs()
        val lines = if (f.exists()) f.readLines().toMutableList() else mutableListOf()
        lines.removeAll { it.substringBefore('\t') == ssid }
        lines.add("$ssid\t$pass")
        f.writeText(lines.joinToString("\n") + "\n")
        Shell.cmd("chmod 600 $CREDS_FILE").exec()
    }

    // function:loadPassword — returns saved password for ssid, "" if none. calls: File.readLines.
    internal fun loadPassword(ssid: String): String {
        val f = java.io.File(CREDS_FILE)
        if (!f.exists()) return ""
        for (line in f.readLines()) {
            val parts = line.split('\t', limit = 2)
            if (parts.size == 2 && parts[0] == ssid) return parts[1]
        }
        return ""
    }

    // function:connectNetwork — saves creds, fires cmd wifi connect-network, polls up to 10s. calls: savePassword, Shell.cmd.
    internal fun connectNetwork(ssid: String, pass: String): Boolean {
        savePassword(ssid, pass)
        val safeSsid = ssid.replace("'", "'\\''")
        val safePass = pass.replace("'", "'\\''")
        Shell.cmd("cmd wifi connect-network '$safeSsid' wpa2 '$safePass'").exec()
        for (i in 0 until 20) {
            Thread.sleep(500)
            if (wpaState() == "COMPLETED") return true
        }
        return false
    }


}