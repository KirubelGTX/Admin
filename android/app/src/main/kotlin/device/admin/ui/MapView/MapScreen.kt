// MapScreen.kt — Map page of the dashboard, shows the offline map full screen.
// Back is handled by the dashboard (phone back button closes the page).
// Calls MapHost.
package device.admin.ui.MapView

import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.DarkMode
import androidx.compose.material.icons.rounded.LightMode
import androidx.compose.material.icons.rounded.MyLocation
import androidx.compose.material3.FloatingActionButton
import androidx.compose.material3.Icon
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import device.admin.MapView.MapHost
import device.admin.MapView.MapMode

// function:MapScreen — Map page, fills the screen with the offline map. calls: MapHost.
@Composable
fun MapScreen() {
    var followTick by remember { mutableIntStateOf(0) }
    var dark by remember { mutableStateOf(MapMode.loadDark()) }
    Box(Modifier.fillMaxSize()) {
        MapHost(modifier = Modifier.fillMaxSize(), followTick = followTick, dark = dark)
        FloatingActionButton(
            onClick = { followTick++ },
            modifier = Modifier.align(Alignment.BottomEnd).padding(24.dp)
        ) { Icon(Icons.Rounded.MyLocation, contentDescription = "My location") }
        FloatingActionButton(
            onClick = { dark = !dark; MapMode.saveDark(dark) },
            modifier = Modifier.align(Alignment.TopEnd).statusBarsPadding().padding(24.dp)
        ) { Icon(if (dark) Icons.Rounded.LightMode else Icons.Rounded.DarkMode, contentDescription = "Dark or light map") }
    }
}