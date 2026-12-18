// MapFiles.kt — checks that the offline map files really exist on the phone.
// Needs the map file, the 4 font folders and at least one full style with its 4 sprite files.
// Logs what is missing (tag MapFiles). Used by DashboardScreen to show or hide the Map button.
package device.admin.MapView

import android.util.Log
import java.io.File

private const val DIR = "/data/admin/Map"
private val fonts = listOf("Noto Sans Regular", "Noto Sans Medium", "Noto Sans Italic", "Noto Sans Devanagari Regular v1")
private val spriteParts = listOf(".json", ".png", "@2x.json", "@2x.png")

// function:missingFor — lists the missing files of one style (style file + its 4 sprite files). calls: File.exists.
private fun missingFor(styleFile: String, sprite: String): List<String> =
    (listOf(styleFile) + spriteParts.map { "sprites/v4/$sprite$it" }).filter { !File(DIR, it).exists() }

// function:mapFilesReady — true if map file, 4 font folders and one full style exist, logs what is missing. calls: missingFor, File.isDirectory, Log.
fun mapFilesReady(): Boolean {
    val missing = mutableListOf<String>()
    if (!File(DIR, "EthiopiaMap.pmtiles").exists()) missing += "EthiopiaMap.pmtiles"
    fonts.filter { !File(DIR, "fonts/$it").isDirectory }.forEach { missing += "fonts/$it" }
    val light = missingFor("MapStyle.json", "light")
    val dark = missingFor("MapStyleDark.json", "dark")
    if (light.isNotEmpty() && dark.isNotEmpty()) missing += "no full style: light misses $light, dark misses $dark"
    if (missing.isNotEmpty()) Log.w("MapFiles", "missing: $missing")
    return missing.isEmpty()
}