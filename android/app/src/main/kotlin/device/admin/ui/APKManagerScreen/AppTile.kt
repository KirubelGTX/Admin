// AppTile.kt — one app row: icon, name, status badges, package name.
// Long-press opens the actions sheet.
// Reads the list files to show the badges.
// Used by AppList.kt.

package device.admin.ui

import android.content.Context
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.*
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.*
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import device.admin.Blacklist
import device.admin.Greylist
import device.admin.Imprisoned
import device.admin.Locked
import device.admin.Redlist
import device.admin.Scanner

// function:AppTile — one app row: icon + name + badges, long-press = actions sheet. calls: AppActionsSheet.
@OptIn(ExperimentalFoundationApi::class)
@Composable
fun AppTile(
    app: Scanner.AppEntry,
    ctx: Context,
    maxVolume: Int,
    onSnack: (String) -> Unit,
    onReload: () -> Unit
) {
    var showSheet by remember { mutableStateOf(false) }

    if (showSheet) {
        AppActionsSheet(
            app = app,
            ctx = ctx,
            maxVolume = maxVolume,
            onDismiss = { showSheet = false },
            onSnack = onSnack,
            onReload = { showSheet = false; onReload() }
        )
    }

    Row(
        modifier = Modifier
            .fillMaxWidth()
            .combinedClickable(onLongClick = { showSheet = true }, onClick = {})
            .padding(horizontal = 16.dp, vertical = 10.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        AppIcon(iconB64 = app.icon, modifier = Modifier.size(36.dp))
        Spacer(Modifier.width(12.dp))
        Column(modifier = Modifier.weight(1f)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(app.label, color = Color.White, fontSize = 14.sp, fontWeight = FontWeight.Medium)
                Spacer(Modifier.width(6.dp))
                if (Blacklist.apps.contains(app.packageName))
                    Icon(Icons.Rounded.Block, null, tint = RedAcc, modifier = Modifier.size(13.dp))
                if (Greylist.apps.contains(app.packageName))
                    Icon(Icons.Rounded.Pause, null, tint = Color.Gray, modifier = Modifier.size(13.dp))
                if (Locked.apps.contains(app.packageName))
                    Icon(Icons.Rounded.Lock, null, tint = Color(0xFFFFAB00), modifier = Modifier.size(13.dp))
                if (Imprisoned.apps.contains(app.packageName))
                    Icon(Icons.Rounded.LockClock, null, tint = Color(0xFF7C4DFF), modifier = Modifier.size(13.dp))
                if (Redlist.apps.contains(app.packageName))
                    Icon(Icons.Rounded.WifiOff, null, tint = RedAcc, modifier = Modifier.size(13.dp))
            }
            Text(app.packageName, color = Color.Gray, fontSize = 11.sp)
        }
    }
    HorizontalDivider(color = Color.White.copy(alpha = 0.05f), thickness = 0.5.dp)
}