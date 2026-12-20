// LocationRem.kt — saves and loads location reminders (name + line + picked side) in a text file.
// One line per reminder: name|aLat,aLon,bLat,bLon,side. Disk: /data/admin/Configurations/Main/locationRems.txt.
// Called by LocationTracker and LineDrawScreen.
package device.admin

import java.io.File

// data class:LocationRemEntry — one saved location reminder.
data class LocationRemEntry(val name: String, val line: GeoLine)

// object:LocationRem — disk store for location reminders.
object LocationRem {

    private const val PATH = "/data/admin/Configurations/Main/locationRems.txt"

    // function:getAll — reads the file and returns every reminder. calls: File.readLines.
    fun getAll(): List<LocationRemEntry> {
        val f = File(PATH)
        if (!f.exists()) return emptyList()
        return f.readLines().mapNotNull { line ->
            val p = line.split("|")
            if (p.size != 2) return@mapNotNull null
            val c = p[1].split(",")
            if (c.size != 5) return@mapNotNull null
            val aLat = c[0].toDoubleOrNull() ?: return@mapNotNull null
            val aLon = c[1].toDoubleOrNull() ?: return@mapNotNull null
            val bLat = c[2].toDoubleOrNull() ?: return@mapNotNull null
            val bLon = c[3].toDoubleOrNull() ?: return@mapNotNull null
            val side = c[4].toIntOrNull() ?: return@mapNotNull null
            LocationRemEntry(p[0], GeoLine(aLat, aLon, bLat, bLon, side))
        }
    }

    // function:add — appends one reminder line to disk. calls: File.appendText.
    fun add(name: String, l: GeoLine) {
        val f = File(PATH)
        f.parentFile?.mkdirs()
        f.appendText("$name|${l.aLat},${l.aLon},${l.bLat},${l.bLon},${l.side}\n")
    }

    // function:erase — removes every line whose name matches. calls: File.readLines, File.writeText.
    fun erase(name: String) {
        val f = File(PATH)
        if (!f.exists()) return
        val kept = f.readLines().filter { it.substringBefore("|") != name }
        f.writeText(kept.joinToString("\n") + if (kept.isNotEmpty()) "\n" else "")
    }
}