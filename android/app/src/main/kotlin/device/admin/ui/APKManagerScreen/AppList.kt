// AppList.kt — lazy list of app rows.
// Gives each AppTile its app, volume max and callbacks.
// Used by APKManagerScreen.kt.

package device.admin.ui

import android.content.Context
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import device.admin.Scanner

// function:AppList — lazy list of AppTile rows. calls: AppTile.
@Composable
fun AppList(
    apps: List<Scanner.AppEntry>,
    ctx: Context,
    maxVolume: Int,
    onSnack: (String) -> Unit,
    onReload: () -> Unit
) {
    LazyColumn(modifier = Modifier.fillMaxSize()) {
        items(apps, key = { it.packageName }) { app ->
            AppTile(app = app, ctx = ctx, maxVolume = maxVolume, onSnack = onSnack, onReload = onReload)
        }
    }
}