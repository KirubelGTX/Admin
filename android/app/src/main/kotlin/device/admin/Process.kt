// Process.kt — owns the Process page backend. Lists all running processes
// with pid + SELinux context via `ps -AZ`, sends signals via shell, and
// grants root by flipping uid + SELinux domain of a target pid to su.
// Exposes one MethodChannel (device.admin/process) with 3 methods:
// getProcesses, sendSignal, grantRoot. called from Process.dart.
package device.admin


import java.io.FileOutputStream

// object:Process — singleton owning process listing, signal sending, and root granting.
object Process {

    // function:parsePsLine — splits one "ps -AZ" line into label/user/pid/name; returns null on header/bad line. calls: nothing.
    fun parsePsLine(line: String): Map<String, String>? {
        val t = line.trim()
        if (t.isEmpty() || t.startsWith("LABEL") || t.startsWith("USER")) return null
        val parts = t.split(Regex("\\s+"))
        if (parts.size < 9) return null
        val pid = parts[2].toIntOrNull() ?: return null
        return mapOf("label" to parts[0], "user" to parts[1], "pid" to pid.toString(), "name" to parts.last())
    }

    // function:getProcesses — runs "ps -AZ" via Shell, parses every line into a list of maps. calls: Shell.cmd, parsePsLine.
    fun getProcesses(): List<Map<String, String>> {
        val r = Shell.cmd("ps -AZ").exec()
        val out = mutableListOf<Map<String, String>>()
        for (line in r.out) {
            parsePsLine(line)?.let { out.add(it) }
        }
        return out
    }

    // function:sendSignal — runs "kill -<signal> <pid>" via Shell, returns true on success. calls: Shell.cmd.
    fun sendSignal(pid: Int, signal: String): Boolean {
        val r = Shell.cmd("kill -$signal $pid").exec()
        return r.isSuccess
    }

    // function:grantRoot — writes "uid <pid> 0" then "permissive <domain>" to /proc/selset with 100ms gap, returns true if both writes land. calls: FileOutputStream, Thread.sleep.
    fun grantRoot(pid: Int, domain: String): Boolean {
        return try {
            FileOutputStream("/proc/selset").use { it.write("uid $pid 0\n".toByteArray()) }
            Thread.sleep(100)
            FileOutputStream("/proc/selset").use { it.write("permissive $domain\n".toByteArray()) }
            true
        } catch (e: Throwable) {
            android.util.Log.e("Process", "grantRoot failed for $pid: ${e.message}")
            false
        }
    }


}