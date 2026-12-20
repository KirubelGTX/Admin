// LocationRem.kt — saves and loads location reminders (name + many lines, each with a picked side + optional description) in a text file.
// One line per reminder: name|aLat,aLon,bLat,bLon,side;...|desc. Disk: /data/admin/Configurations/Main/locationRems.txt.
// Called by LocationTracker and TopicsScreen.
package device.admin

import java.io.File

// data class:LocationRemEntry — one saved location reminder.
data class LocationRemEntry(val name: String, val lines: List<GeoLine>, val desc: String = "")

// object:LocationRem — disk store for location reminders.
object LocationRem {

    private const val PATH = "/data/admin/Configurations/Main/locationRems.txt"

    // function:getAll — reads the file and returns every reminder. calls: File.readLines.
    fun getAll(): List<LocationRemEntry> {
        val f = File(PATH)
        if (!f.exists()) return emptyList()
        return f.readLines().mapNotNull { line ->
            val p = line.split("|")
            if (p.size != 2 && p.size != 3) return@mapNotNull null
            val lines = p[1].split(";").mapNotNull { parseLine(it) }
            if (lines.isEmpty()) null else LocationRemEntry(p[0], lines, p.getOrElse(2) { "" })
        }
    }

    // function:parseLine — turns "aLat,aLon,bLat,bLon,side" into a GeoLine, null if broken. calls: toDoubleOrNull.
    private fun parseLine(s: String): GeoLine? {
        val c = s.split(",")
        if (c.size != 5) return null
        val aLat = c[0].toDoubleOrNull() ?: return null
        val aLon = c[1].toDoubleOrNull() ?: return null
        val bLat = c[2].toDoubleOrNull() ?: return null
        val bLon = c[3].toDoubleOrNull() ?: return null
        val side = c[4].toIntOrNull() ?: return null
        return GeoLine(aLat, aLon, bLat, bLon, side)
    }

    // function:add — appends one reminder (all its lines + description) to disk. calls: File.appendText.
    fun add(name: String, ls: List<GeoLine>, desc: String = "") {
        val f = File(PATH)
        f.parentFile?.mkdirs()
        val cleanDesc = desc.replace("|", " ").replace("\n", " ").replace("\r", " ")
        f.appendText("$name|" + ls.joinToString(";") { "${it.aLat},${it.aLon},${it.bLat},${it.bLon},${it.side}" } + "|$cleanDesc\n")
    }

    // function:erase — removes every line whose name matches. calls: File.readLines, File.writeText.
    fun erase(name: String) {
        val f = File(PATH)
        if (!f.exists()) return
        val kept = f.readLines().filter { it.substringBefore("|") != name }
        f.writeText(kept.joinToString("\n") + if (kept.isNotEmpty()) "\n" else "")
    }
}