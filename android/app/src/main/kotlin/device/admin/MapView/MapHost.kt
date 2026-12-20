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
import org.maplibre.android.annotations.MarkerOptions
import org.maplibre.android.annotations.PolylineOptions
import org.maplibre.android.maps.MapLibreMapOptions
import org.maplibre.android.maps.MapView
import org.maplibre.android.maps.MapLibreMap
import org.maplibre.android.maps.Style
import org.maplibre.android.style.layers.LineLayer
import org.maplibre.android.style.layers.PropertyFactory
import org.maplibre.android.style.sources.GeoJsonSource
import org.maplibre.geojson.LineString
import org.maplibre.geojson.Point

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

// function:drawGlow — removes old glow, then adds soft glow lines on both sides of the line. calls: map.getStyle, GeoJsonSource, glowSide.
private fun drawGlow(map: MapLibreMap, p: List<LatLng>, side: Int) {
    map.getStyle { style ->
        listOf("glowL0", "glowL1", "glowL2", "glowR0", "glowR1", "glowR2").forEach { style.removeLayer(it) }
        style.removeSource("glowSrc")
        if (p.size != 2) return@getStyle
        style.addSource(GeoJsonSource("glowSrc", LineString.fromLngLats(listOf(Point.fromLngLat(p[0].longitude, p[0].latitude), Point.fromLngLat(p[1].longitude, p[1].latitude)))))
        glowSide(style, "glowL", -1f, 0xFF00E5FF.toInt(), side)
        glowSide(style, "glowR", 1f, 0xFFFF2DAA.toInt(), side)
    }
}

// function:glowSide — adds the glow layers for one side, 3 fat bright ones if picked, 1 faint one if not. calls: LineLayer, style.addLayer.
private fun glowSide(style: Style, id: String, dir: Float, color: Int, side: Int) {
    val picked = side * dir < 0
    val widths = if (picked) listOf(70f, 40f, 18f) else listOf(26f)
    val alphas = if (picked) listOf(0.18f, 0.28f, 0.45f) else listOf(if (side == 0) 0.25f else 0.1f)
    widths.forEachIndexed { i, w ->
        style.addLayer(LineLayer(id + i, "glowSrc").withProperties(
            PropertyFactory.lineColor(color), PropertyFactory.lineWidth(w), PropertyFactory.lineOffset(dir * w / 2),
            PropertyFactory.lineBlur(w / 2), PropertyFactory.lineOpacity(alphas[i])))
    }
}

// function:MapHost — shows the offline map and forwards lifecycle events to it. calls: buildMapView, LifecycleEventObserver.
@Composable
fun MapHost(modifier: Modifier = Modifier, followTick: Int, dark: Boolean, points: List<LatLng> = emptyList(), side: Int = 0, onTap: ((LatLng) -> Unit)? = null) {
    val context = androidx.compose.ui.platform.LocalContext.current
    val lifeOwner = androidx.compose.ui.platform.LocalLifecycleOwner.current
    val mapView = remember { buildMapView(context) }
    val pointsState = androidx.compose.runtime.rememberUpdatedState(points)
    val sideState = androidx.compose.runtime.rememberUpdatedState(side)
    val tapState = androidx.compose.runtime.rememberUpdatedState(onTap)
    LaunchedEffect(dark) {
        mapView.getMapAsync { map ->
            map.setStyle(Style.Builder().fromUri(pickStyleUri(dark)))
        }
    }
    LaunchedEffect(followTick) {
        if (followTick > 0) mapView.getMapAsync { map -> followMe(context, map) }
    }
    LaunchedEffect(Unit) {
        mapView.addOnDidFinishLoadingStyleListener { mapView.getMapAsync { map -> drawGlow(map, pointsState.value, sideState.value) } }
        mapView.getMapAsync { map ->
            map.addOnMapClickListener { ll ->
                val t = tapState.value
                if (t != null) { t(ll); true } else false
            }
        }
    }
    LaunchedEffect(points, side) {
        mapView.getMapAsync { map ->
            map.clear()
            val p = pointsState.value
            p.forEach { map.addMarker(MarkerOptions().position(it)) }
            drawGlow(map, p, sideState.value)
            if (p.size == 2) {
                val a = p[0]; val b = p[1]
                map.addPolyline(PolylineOptions().add(a, b).width(6f).color(0xFF00E5FF.toInt()))
            }
        }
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