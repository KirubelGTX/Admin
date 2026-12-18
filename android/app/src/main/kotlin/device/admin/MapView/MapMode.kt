// MapMode.kt — saves and loads the map dark/light mode as a tiny text file.
// The file holds the word dark or light, its path comes from MapPaths.
// Used by MapScreen.
package device.admin.MapView

import android.util.Log
import java.io.File

// object:MapMode — reads and writes the dark/light choice. calls: File.
object MapMode {
    private val file = File(MapPaths.MODE_FILE)

    // function:loadDark — true if the saved mode is dark, false if light or no file. calls: File.readText.
    fun loadDark(): Boolean = try {
        file.exists() && file.readText().trim() == "dark"
    } catch (e: Exception) {
        Log.w("MapMode", "load failed", e)
        false
    }

    // function:saveDark — writes the word dark or light into the mode file. calls: File.writeText.
    fun saveDark(dark: Boolean) {
        try {
            file.writeText(if (dark) "dark" else "light")
        } catch (e: Exception) {
            Log.w("MapMode", "save failed", e)
        }
    }
}