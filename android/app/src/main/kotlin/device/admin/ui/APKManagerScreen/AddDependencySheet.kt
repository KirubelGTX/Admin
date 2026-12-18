// AddDependencySheet.kt — checkbox picker of restricted apps to add as dependencies.
// Shows imprisoned, greylisted and redlisted apps only.
// Writes new picks into Dependencies.
// Used by DependenciesSheet.kt.

package device.admin.ui

import android.content.Context
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Checkbox
import androidx.compose.material3.CheckboxDefaults
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import device.admin.Dependencies
import device.admin.Greylist
import device.admin.Imprisoned
import device.admin.Redlist
import device.admin.Scanner
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

// function:AddDependencySheet — checkbox picker of restricted apps (imprisoned/grey/red) to add as deps. calls: Scanner.getInstalledApps, Dependencies.add.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun AddDependencySheet(
    pkg: String, name: String, ctx: Context,
    existing: List<String>,
    onDismiss: () -> Unit, onSnack: (String) -> Unit
) {
    val scope = rememberCoroutineScope()
    var allApps by remember { mutableStateOf<List<Scanner.AppEntry>>(emptyList()) }
    var selected by remember { mutableStateOf(existing.toMutableSet()) }

    LaunchedEffect(Unit) {
        withContext(Dispatchers.IO) {
            val apps = Scanner.getInstalledApps(ctx).filter { app ->
                app.packageName != pkg &&
                (Imprisoned.apps.contains(app.packageName) ||
                 Greylist.apps.contains(app.packageName) ||
                 Redlist.apps.contains(app.packageName))
            }
            withContext(Dispatchers.Main) { allApps = apps }
        }
    }

    ModalBottomSheet(onDismissRequest = onDismiss, containerColor = CardBg) {
        Column(modifier = Modifier.padding(bottom = 24.dp)) {
            HideBarsInDialog()
            Text("Add dependency to $name", color = Color.White, fontWeight = FontWeight.Bold,
                modifier = Modifier.padding(horizontal = 16.dp, vertical = 8.dp))
            if (allApps.isEmpty()) {
                Text("No restricted apps available", color = Color.Gray,
                    modifier = Modifier.padding(horizontal = 16.dp))
            }
            LazyColumn(modifier = Modifier.heightIn(max = 400.dp)) {
                items(allApps, key = { it.packageName }) { app ->
                    val checked = selected.contains(app.packageName)
                    Row(modifier = Modifier.fillMaxWidth()
                        .clickable {
                            selected = if (checked) (selected - app.packageName).toMutableSet()
                            else (selected + app.packageName).toMutableSet()
                        }
                        .padding(horizontal = 16.dp, vertical = 8.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Checkbox(checked = checked, onCheckedChange = null,
                            colors = CheckboxDefaults.colors(checkedColor = CyanAccent))
                        Spacer(Modifier.width(12.dp))
                        Column {
                            Text(app.label, color = Color.White, fontSize = 14.sp)
                            Text(app.packageName, color = Color.Gray, fontSize = 11.sp)
                        }
                    }
                }
            }
            Button(
                onClick = {
                    scope.launch(Dispatchers.IO) {
                        val newlyAdded = selected - existing.toSet()
                        newlyAdded.forEach { Dependencies.add(pkg, it) }
                        withContext(Dispatchers.Main) { onDismiss() }
                    }
                },
                modifier = Modifier.padding(horizontal = 16.dp).fillMaxWidth(),
                colors = ButtonDefaults.buttonColors(containerColor = CyanAccent)
            ) { Text("Done", color = Color.Black, fontWeight = FontWeight.Bold) }
        }
    }
}