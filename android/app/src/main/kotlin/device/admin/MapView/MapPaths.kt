// MapPaths.kt — holds the phone path of the offline map style file.
// The style points to the .pmtiles, fonts and sprites in the same folder.
// Used by MapHost.
package device.admin.MapView

// object:MapPaths — holds the style file uri. calls: nothing.
object MapPaths {
    const val STYLE_URI = "file:///data/admin/Map/MapStyle.json"
    const val DARK_STYLE_URI = "file:///data/admin/Map/MapStyleDark.json"
    const val MODE_FILE = "/data/admin/Map/MapMode.txt"
}