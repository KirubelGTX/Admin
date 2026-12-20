// LineDrawScreen.kt — full-screen map: every 2 tapped points = 1 line, both halves get shaded, tap the half you want for each line.
// Shows hint, Undo, Cancel, Save. Save needs an even dot count and a side on every line, then hands all lines to the caller.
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

// function:LineDrawScreen — map page: tap point pairs, pick a half per line, Save returns the list of GeoLines. calls: MapHost, LineTouch.sideOf.
@Composable
fun LineDrawScreen(onSave: (List<GeoLine>) -> Unit, onCancel: () -> Unit) {
    val sides = remember { mutableStateListOf<Int>() }
    var followTick by remember { mutableIntStateOf(0) }
    val dark = remember { MapMode.loadDark() }
    val points = remember { mutableStateListOf<LatLng>() }
    val hint = when {
        points.isEmpty() -> "Tap 2 points to draw a line"
        points.size % 2 == 1 -> "Tap the 2nd point of this line"
        sides.last() == 0 -> "Tap the shaded side you want"
        else -> "Tap 2 more points for another line, or Save"
    }
    Box(Modifier.fillMaxSize()) {
        MapHost(
            modifier = Modifier.fillMaxSize(), followTick = followTick, dark = dark,
            points = points.toList(), sides = sides.toList(),
            onTap = { ll ->
                val n = points.size
                if (n % 2 == 1) { points.add(ll); sides.add(0) }
                else if (n > 0 && sides.last() == 0) {
                    val a = points[n - 2]; val b = points[n - 1]
                    sides[sides.size - 1] = LineTouch.sideOf(a.latitude, a.longitude, b.latitude, b.longitude, ll.latitude, ll.longitude)
                }
                else points.add(ll)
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
            Button(onClick = {
                if (sides.isNotEmpty() && sides.last() != 0) sides[sides.size - 1] = 0
                else if (points.isNotEmpty()) {
                    if (points.size % 2 == 0) sides.removeAt(sides.size - 1)
                    points.removeAt(points.size - 1)
                }
            }) { Text("Undo") }
            Button(
                enabled = points.isNotEmpty() && points.size % 2 == 0 && sides.all { it != 0 },
                onClick = { onSave(List(points.size / 2) { k -> GeoLine(points[k * 2].latitude, points[k * 2].longitude, points[k * 2 + 1].latitude, points[k * 2 + 1].longitude, sides[k]) }) }
            ) { Text("Save") }
        }
        FloatingActionButton(
            onClick = { followTick++ },
            modifier = Modifier.align(Alignment.TopEnd).statusBarsPadding().padding(24.dp)
        ) { Icon(Icons.Rounded.MyLocation, contentDescription = "My location") }
    }
}