// MapStylePick.kt — picks which style file to load, falls back to the other mode if the wanted file is missing.
// Logs to logcat (tag MapStylePick) when it falls back or when both files are missing.
// Used by MapHost.
package device.admin.MapView

import android.util.Log
import java.io.File

// function:pickStyleUri — returns the wanted style uri, or the other one if the wanted file is missing. calls: File.exists, Log.
fun pickStyleUri(dark: Boolean): String {
    val wanted = if (dark) MapPaths.DARK_STYLE_URI else MapPaths.STYLE_URI
    val other = if (dark) MapPaths.STYLE_URI else MapPaths.DARK_STYLE_URI
    if (File(wanted.removePrefix("file://")).exists()) return wanted
    if (File(other.removePrefix("file://")).exists()) {
        Log.w("MapStylePick", "missing $wanted, using $other")
        return other
    }
    Log.e("MapStylePick", "both style files missing")
    return wanted
}