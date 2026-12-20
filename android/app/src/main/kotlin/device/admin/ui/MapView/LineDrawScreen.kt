// LineDrawScreen.kt — full-screen map: tap 2 points = 1 line, both halves get shaded, tap the half you want.
// Shows hint, Undo, Cancel, Save. Save hands the line + picked half to the caller.
// Calls MapHost, LineTouch.
package device.admin.ui.MapView

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.MyLocation
import androidx.compose.material3.Button
import androidx.compose.material3.FloatingActionButton
import androidx.compose.material3.Icon
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp
import device.admin.GeoLine
import device.admin.LineTouch
import device.admin.MapView.MapHost
import device.admin.MapView.MapMode
import org.maplibre.android.geometry.LatLng

// function:LineDrawScreen — map page: tap 2 points, tap a shaded half, Save returns the GeoLine. calls: MapHost, LineTouch.sideOf.
@Composable
fun LineDrawScreen(onSave: (GeoLine) -> Unit, onCancel: () -> Unit) {
    var side by remember { mutableIntStateOf(0) }
    var followTick by remember { mutableIntStateOf(0) }
    val dark = remember { MapMode.loadDark() }
    val points = remember { mutableStateListOf<LatLng>() }
    val hint = when {
        points.size < 2 -> "Tap 2 points to draw the line"
        side == 0 -> "Tap the shaded side you want"
        else -> "Ready, press Save"
    }
    Box(Modifier.fillMaxSize()) {
        MapHost(
            modifier = Modifier.fillMaxSize(), followTick = followTick, dark = dark,
            points = points.toList(), side = side,
            onTap = { ll ->
                if (points.size < 2) points.add(ll)
                else side = LineTouch.sideOf(points[0].latitude, points[0].longitude, points[1].latitude, points[1].longitude, ll.latitude, ll.longitude)
            }
        )
        Surface(
            color = Color(0xFF1A1A1A), shape = RoundedCornerShape(12.dp),
            modifier = Modifier.align(Alignment.TopCenter).statusBarsPadding().padding(16.dp)
        ) { Text(hint, color = Color.White, modifier = Modifier.padding(12.dp)) }
        Row(
            Modifier.align(Alignment.BottomCenter).padding(24.dp),
            horizontalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            Button(onClick = onCancel) { Text("Cancel") }
            Button(onClick = { if (side != 0) side = 0 else if (points.isNotEmpty()) points.removeAt(points.size - 1) }) { Text("Undo") }
            Button(
                enabled = points.size == 2 && side != 0,
                onClick = { onSave(GeoLine(points[0].latitude, points[0].longitude, points[1].latitude, points[1].longitude, side)) }
            ) { Text("Save") }
        }
        FloatingActionButton(
            onClick = { followTick++ },
            modifier = Modifier.align(Alignment.TopEnd).statusBarsPadding().padding(24.dp)
        ) { Icon(Icons.Rounded.MyLocation, contentDescription = "My location") }
    }
}