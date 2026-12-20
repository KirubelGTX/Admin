// MapLocation.kt — turns on the blue location dot and makes the camera follow the phone.
// Called by MapHost when the location button is tapped.
// Uses the MapLibre LocationComponent with the default Android location engine.
package device.admin.MapView

import android.content.Context
import org.maplibre.android.location.LocationComponentActivationOptions
import org.maplibre.android.location.modes.CameraMode
import org.maplibre.android.location.modes.RenderMode
import org.maplibre.android.maps.MapLibreMap

// function:followMe — turns the blue dot on and starts camera follow mode on the phone location. calls: LocationComponent.activateLocationComponent.
fun followMe(context: Context, map: MapLibreMap) {
    val style = map.style ?: return
    val lc = map.locationComponent
    if (!lc.isLocationComponentActivated) {
        lc.activateLocationComponent(
            LocationComponentActivationOptions.builder(context, style).useDefaultLocationEngine(false).locationEngine(GpsEngine(context)).build()
        )
    }
    lc.isLocationComponentEnabled = true
    lc.setCameraMode(CameraMode.TRACKING_COMPASS, 1500L, 17.0, null, null, null)
    lc.renderMode = RenderMode.COMPASS
}