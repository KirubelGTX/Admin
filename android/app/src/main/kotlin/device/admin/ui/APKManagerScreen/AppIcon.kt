// AppIcon.kt — shows an app icon from a base64 PNG.
// Falls back to the android icon when there is none or decoding fails.
// Used by AppTile.kt and ImprisonedScreen.kt.

package device.admin.ui

import android.graphics.BitmapFactory
import android.util.Base64
import androidx.compose.foundation.Image
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Android
import androidx.compose.material3.Icon
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.unit.dp

// function:AppIcon — decodes base64 PNG and shows it, fallback to android icon. calls: BitmapFactory.
@Composable
fun AppIcon(iconB64: String?, modifier: Modifier = Modifier) {
    if (iconB64 != null) {
        val bmp = remember(iconB64) {
            runCatching {
                val bytes = Base64.decode(iconB64, Base64.NO_WRAP)
                BitmapFactory.decodeByteArray(bytes, 0, bytes.size)?.asImageBitmap()
            }.getOrNull()
        }
        if (bmp != null) {
            Image(bitmap = bmp, contentDescription = null, modifier = modifier.clip(RoundedCornerShape(6.dp)))
            return
        }
    }
    Icon(Icons.Rounded.Android, contentDescription = null, tint = Color.Gray, modifier = modifier)
}