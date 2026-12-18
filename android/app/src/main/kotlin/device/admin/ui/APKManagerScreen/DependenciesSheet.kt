// DependenciesSheet.kt — sheet listing the dependencies of one app.
// Each row can be removed, "+ Add" opens the picker.
// Reads and writes Dependencies.
// Used by AppActionsSheet.kt and ImprisonedScreen.kt.

package device.admin.ui

import android.content.Context
import androidx.compose.foundation.layout.*
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Delete
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import device.admin.Dependencies
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

// function:DependenciesSheet — lists deps for a pkg, remove + add picker. calls: Dependencies.get, Dependencies.remove, AddDependencySheet.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun DependenciesSheet(
    pkg: String, name: String, ctx: Context,
    onDismiss: () -> Unit, onSnack: (String) -> Unit
) {
    val scope = rememberCoroutineScope()
    var deps by remember { mutableStateOf(Dependencies.get(pkg)) }
    var showAdd by remember { mutableStateOf(false) }

    if (showAdd) {
        AddDependencySheet(pkg = pkg, name = name, ctx = ctx, existing = deps,
            onDismiss = { showAdd = false; deps = Dependencies.get(pkg) },
            onSnack = onSnack)
        return
    }

    ModalBottomSheet(onDismissRequest = onDismiss, containerColor = CardBg) {
        Column(modifier = Modifier.padding(bottom = 24.dp)) {
            HideBarsInDialog()
            Text("Dependencies of $name", color = Color.White, fontWeight = FontWeight.Bold,
                modifier = Modifier.padding(horizontal = 16.dp, vertical = 8.dp))
            if (deps.isEmpty()) {
                Text("No dependencies yet", color = Color.Gray, modifier = Modifier.padding(horizontal = 16.dp))
            }
            deps.forEach { dep ->
                Row(modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 4.dp),
                    verticalAlignment = Alignment.CenterVertically) {
                    Text(dep, color = Color.White, modifier = Modifier.weight(1f))
                    IconButton(onClick = {
                        scope.launch(Dispatchers.IO) {
                            Dependencies.remove(pkg, dep)
                            withContext(Dispatchers.Main) { deps = Dependencies.get(pkg) }
                        }
                    }) { Icon(Icons.Rounded.Delete, null, tint = RedAcc) }
                }
            }
            SheetItem("+ Add") { showAdd = true }
        }
    }
}