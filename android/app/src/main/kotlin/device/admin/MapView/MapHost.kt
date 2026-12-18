// MapHost.kt — creates the MapLibre map view and loads the offline style.
// Starts the camera on Addis Ababa and passes app lifecycle events to the map.
// Called by MapScreen. Reads the style path from MapPaths.
package device.admin.MapView

import android.content.Context
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import org.maplibre.android.MapLibre
import org.maplibre.android.camera.CameraPosition
import org.maplibre.android.geometry.LatLng
import org.maplibre.android.maps.MapLibreMapOptions
import org.maplibre.android.maps.MapView
import org.maplibre.android.maps.Style

// function:buildMapView — inits MapLibre, makes the map view, loads the offline style, puts camera on Addis. calls: MapLibre.getInstance, MapView.getMapAsync.
private fun buildMapView(context: Context): MapView {
    MapLibre.getInstance(context)
    val view = MapView(context, MapLibreMapOptions.createFromAttributes(context).textureMode(true))
    view.onCreate(null)
    view.getMapAsync { map ->
        map.cameraPosition = CameraPosition.Builder().target(LatLng(9.03, 38.74)).zoom(10.0).build()
    }
    return view
}

// function:MapHost — shows the offline map and forwards lifecycle events to it. calls: buildMapView, LifecycleEventObserver.
@Composable
fun MapHost(modifier: Modifier = Modifier, followTick: Int, dark: Boolean) {
    val context = androidx.compose.ui.platform.LocalContext.current
    val lifeOwner = androidx.compose.ui.platform.LocalLifecycleOwner.current
    val mapView = remember { buildMapView(context) }
    LaunchedEffect(dark) {
        mapView.getMapAsync { map ->
            map.setStyle(Style.Builder().fromUri(pickStyleUri(dark)))
        }
    }
    LaunchedEffect(followTick) {
        if (followTick > 0) mapView.getMapAsync { map -> followMe(context, map) }
    }
    DisposableEffect(lifeOwner, mapView) {
        val obs = LifecycleEventObserver { _, event ->
            when (event) {
                Lifecycle.Event.ON_START -> mapView.onStart()
                Lifecycle.Event.ON_RESUME -> mapView.onResume()
                Lifecycle.Event.ON_PAUSE -> mapView.onPause()
                Lifecycle.Event.ON_STOP -> mapView.onStop()
                else -> {}
            }
        }
        lifeOwner.lifecycle.addObserver(obs)
        onDispose {
            lifeOwner.lifecycle.removeObserver(obs)
            mapView.onDestroy()
        }
    }
    AndroidView(factory = { mapView }, modifier = modifier)
}