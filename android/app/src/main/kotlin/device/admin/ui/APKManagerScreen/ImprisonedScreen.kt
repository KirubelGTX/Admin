// ImprisonedScreen.kt — full screen list of imprisoned apps.
// Tap opens the app, long-press gives Unimprison and Dependencies.
// Reads and writes Imprisoned.
// Used by APKManagerScreen.kt.

package device.admin.ui

import android.content.Context
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.ArrowBack
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import device.admin.Imprisoned
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

// function:ImprisonedScreen — full screen list of imprisoned apps, tap=open, long-press=unimprison/deps. calls: Imprisoned.getApps, Imprisoned.unimprison, Imprisoned.open, DependenciesSheet.
@OptIn(ExperimentalMaterial3Api::class, ExperimentalFoundationApi::class)
@Composable
fun ImprisonedScreen(ctx: Context, onBack: () -> Unit, onSnack: (String) -> Unit) {
    val scope = rememberCoroutineScope()
    var apps by remember { mutableStateOf<List<Map<String, String?>>>(emptyList()) }
    var showDepsFor by remember { mutableStateOf<String?>(null) }

    fun reload() {
        scope.launch(Dispatchers.IO) {
            val list = Imprisoned.getApps(ctx)
            withContext(Dispatchers.Main) { apps = list }
        }
    }

    LaunchedEffect(Unit) { reload() }

    showDepsFor?.let { pkg ->
        DependenciesSheet(pkg = pkg, name = pkg, ctx = ctx,
            onDismiss = { showDepsFor = null }, onSnack = onSnack)
    }

    Scaffold(
        containerColor = DarkBg,
        topBar = {
            TopAppBar(
                title = { Text("Imprisoned Apps", color = Color.White, fontWeight = FontWeight.Bold) },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.Rounded.ArrowBack, null, tint = CyanAccent)
                    }
                },
                colors = TopAppBarDefaults.topAppBarColors(containerColor = DarkBg)
            )
        }
    ) { padding ->
        if (apps.isEmpty()) {
            Box(Modifier.padding(padding).fillMaxSize(), contentAlignment = Alignment.Center) {
                Text("No imprisoned apps", color = Color.Gray)
            }
        } else {
            LazyColumn(modifier = Modifier.padding(padding).fillMaxSize()) {
                items(apps, key = { it["packageName"] ?: "" }) { app ->
                    val pkg = app["packageName"] ?: return@items
                    val iconB64 = app["icon"]
                    var showSheet by remember { mutableStateOf(false) }

                    if (showSheet) {
                        ModalBottomSheet(onDismissRequest = { showSheet = false }, containerColor = CardBg) {
                            Column(modifier = Modifier.padding(bottom = 24.dp)) {
                                HideBarsInDialog()
                                SheetItem("Unimprison") {
                                    showSheet = false
                                    scope.launch(Dispatchers.IO) {
                                        Imprisoned.unimprison(pkg)
                                        withContext(Dispatchers.Main) { onSnack("$pkg unimprisoned"); reload() }
                                    }
                                }
                                SheetItem("Dependencies") { showSheet = false; showDepsFor = pkg }
                            }
                        }
                    }

                    Row(
                        modifier = Modifier.fillMaxWidth()
                            .combinedClickable(
                                onClick = {
                                    scope.launch(Dispatchers.IO) { Imprisoned.open(ctx, pkg) }
                                    onBack()
                                },
                                onLongClick = { showSheet = true }
                            )
                            .padding(horizontal = 16.dp, vertical = 10.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        AppIcon(iconB64 = iconB64, modifier = Modifier.size(36.dp))
                        Spacer(Modifier.width(12.dp))
                        Text(pkg, color = Color.White, fontSize = 14.sp)
                    }
                    HorizontalDivider(color = Color.White.copy(alpha = 0.05f), thickness = 0.5.dp)
                }
            }
        }
    }
}