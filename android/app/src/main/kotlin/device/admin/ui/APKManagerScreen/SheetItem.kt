// SheetItem.kt — one tappable text row inside a bottom sheet.
// Used by every sheet in this folder.

package device.admin.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

// function:SheetItem — one tappable row inside a bottom sheet. calls: onClick.
@Composable
fun SheetItem(label: String, onClick: () -> Unit) {
    Text(
        label, color = Color.White, fontSize = 15.sp,
        modifier = Modifier
            .fillMaxWidth()
            .clickable(onClick = onClick)
            .padding(horizontal = 20.dp, vertical = 14.dp)
    )
}