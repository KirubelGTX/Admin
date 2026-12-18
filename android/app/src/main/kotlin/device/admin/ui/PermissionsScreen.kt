// PermissionsScreen.kt — displays all app permissions grouped by category.
// Shows granted vs total progress bar, batch-grants via root shell,
// opens system settings for SPECIAL permissions, and lists ungranted ones.
// No MethodChannel — calls PermissionsRegistry directly.
package device.admin.ui

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import device.admin.MainActivity
import device.admin.PermCategory
import device.admin.PermInfo
import device.admin.PermissionsRegistry
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

// function:PermissionsScreen — full permissions list with filter chips, progress bar, grant all, and ungranted sheet. calls: PermissionsRegistry.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun PermissionsScreen(onBack: () -> Unit) {
    val scope = rememberCoroutineScope()
    val ctx = LocalContext.current
    val clipboard = LocalClipboardManager.current

    var perms by remember { mutableStateOf<List<PermInfo>>(emptyList()) }
    var loading by remember { mutableStateOf(true) }
    var granting by remember { mutableStateOf(false) }
    var filter by remember { mutableStateOf("ALL") }
    var showUngranted by remember { mutableStateOf(false) }

    val categories = listOf("ALL", "NORMAL", "DANGEROUS", "SPECIAL", "HEALTH")

    // function:load — reloads permission list from PermissionsRegistry on IO thread. calls: PermissionsRegistry.getAll.
    fun load() {
        scope.launch {
            loading = true
            val result = withContext(Dispatchers.IO) { PermissionsRegistry.getAll(ctx) }
            perms = result
            loading = false
        }
    }

    LaunchedEffect(Unit) { load() }

    val filtered = if (filter == "ALL") perms
    else perms.filter { it.category.name == filter }

    val grantedCount = perms.count { it.granted }

    if (showUngranted) {
        val ungranted = perms.filter { !it.granted }
        val text = ungranted.joinToString("\n") { "${it.name} — ${it.description}" }
        ModalBottomSheet(
            onDismissRequest = { showUngranted = false },
            containerColor = CardBg,
            shape = RoundedCornerShape(topStart = 20.dp, topEnd = 20.dp)
        ) {
            Column(Modifier.fillMaxWidth().padding(16.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text("${ungranted.size} ungranted",
                        fontWeight = FontWeight.Bold, fontSize = 16.sp, color = Color.White)
                    Spacer(Modifier.weight(1f))
                    Button(
                        onClick = {
                            clipboard.setText(AnnotatedString(text))
                            showUngranted = false
                        },
                        colors = ButtonDefaults.buttonColors(containerColor = Color(0xFFFFAB40)),
                        shape = RoundedCornerShape(8.dp)
                    ) {
                        Icon(Icons.Rounded.ContentCopy, contentDescription = null,
                            tint = Color.Black, modifier = Modifier.size(16.dp))
                        Spacer(Modifier.width(6.dp))
                        Text("Copy All", color = Color.Black, fontWeight = FontWeight.Bold)
                    }
                }
                Spacer(Modifier.height(12.dp))
                LazyColumn(modifier = Modifier.fillMaxWidth()) {
                    items(ungranted) { p ->
                        Column(Modifier.padding(vertical = 4.dp)) {
                            Text(p.name, fontSize = 12.sp, color = RedAcc)
                            Text(p.description, fontSize = 11.sp,
                                color = Color.White.copy(alpha = 0.38f))
                            Divider(color = Color.White.copy(alpha = 0.08f),
                                modifier = Modifier.padding(top = 4.dp))
                        }
                    }
                }
                Spacer(Modifier.height(24.dp))
            }
        }
    }

    Scaffold(
        containerColor = DarkBg,
        topBar = {
            TopAppBar(
                title = {
                    Text("$grantedCount / ${perms.size} granted",
                        fontWeight = FontWeight.Bold, color = CyanAccent)
                },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.Rounded.ArrowBack, contentDescription = "Back", tint = Color.White)
                    }
                },
                actions = {
                    // Grant All button
                    IconButton(
                        onClick = {
                            if (!granting) scope.launch {
                                granting = true
                                withContext(Dispatchers.IO) { PermissionsRegistry.grantAll(ctx) }
                                load()
                                granting = false
                            }
                        }
                    ) {
                        if (granting) {
                            CircularProgressIndicator(
                                color = CyanAccent,
                                strokeWidth = 2.dp,
                                modifier = Modifier.size(18.dp)
                            )
                        } else {
                            Icon(Icons.Rounded.Bolt, contentDescription = "Grant All", tint = CyanAccent)
                        }
                    }
                    // Show Ungranted button
                    IconButton(onClick = { showUngranted = true }) {
                        Icon(Icons.Rounded.WarningAmber, contentDescription = "Show Ungranted",
                            tint = Color(0xFFFFAB40))
                    }
                    // Refresh button
                    IconButton(onClick = { load() }) {
                        Icon(Icons.Rounded.Refresh, contentDescription = "Refresh", tint = Color.White)
                    }
                },
                colors = TopAppBarDefaults.topAppBarColors(
                    containerColor = DarkBg,
                    titleContentColor = CyanAccent
                )
            )
        }
    ) { padding ->
        if (loading) {
            Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
                CircularProgressIndicator(color = CyanAccent)
            }
        } else {
            Column(
                modifier = Modifier
                    .padding(padding)
                    .fillMaxSize()
            ) {
                // Status card
                Card(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(horizontal = 16.dp, vertical = 12.dp),
                    shape = RoundedCornerShape(16.dp),
                    colors = CardDefaults.cardColors(containerColor = CardBg),
                    border = BorderStroke(1.dp, CyanAccent.copy(alpha = 0.3f))
                ) {
                    Column(Modifier.padding(16.dp)) {
                        Text("$grantedCount / ${perms.size} permissions granted",
                            fontSize = 16.sp, fontWeight = FontWeight.Bold, color = CyanAccent)
                        Spacer(Modifier.height(8.dp))
                        LinearProgressIndicator(
                            progress = if (perms.isEmpty()) 0f else grantedCount.toFloat() / perms.size,
                            modifier = Modifier.fillMaxWidth().height(6.dp),
                            color = CyanAccent,
                            trackColor = Color.White.copy(alpha = 0.1f)
                        )
                        Spacer(Modifier.height(8.dp))
                        Text("${perms.size - grantedCount} not granted",
                            color = Color.White.copy(alpha = 0.38f), fontSize = 12.sp)
                    }
                }

                // Filter chips
                LazyRow(
                    modifier = Modifier.fillMaxWidth(),
                    contentPadding = PaddingValues(horizontal = 16.dp),
                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    items(categories) { cat ->
                        val selected = filter == cat
                        FilterChip(
                            selected = selected,
                            onClick = { filter = cat },
                            label = {
                                Text(cat, fontWeight = FontWeight.Bold,
                                    color = if (selected) Color.Black else Color.White)
                            },
                            colors = FilterChipDefaults.filterChipColors(
                                selectedContainerColor = CyanAccent,
                                containerColor = CardBg
                            )
                        )
                    }
                }

                Spacer(Modifier.height(8.dp))

                // Permission list
                LazyColumn(
                    modifier = Modifier.fillMaxSize(),
                    contentPadding = PaddingValues(horizontal = 16.dp, vertical = 4.dp),
                    verticalArrangement = Arrangement.spacedBy(6.dp)
                ) {
                    items(filtered) { p ->
                        val isSpecialUngranted = !p.granted && p.category == PermCategory.SPECIAL
                        Card(
                            shape = RoundedCornerShape(10.dp),
                            colors = CardDefaults.cardColors(containerColor = CardBg),
                            border = BorderStroke(
                                1.dp,
                                if (p.granted) GreenAcc.copy(alpha = 0.4f)
                                else RedAcc.copy(alpha = 0.2f)
                            )
                        ) {
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .padding(horizontal = 12.dp, vertical = 10.dp),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Icon(
                                    if (p.granted) Icons.Rounded.CheckCircle else Icons.Rounded.Cancel,
                                    contentDescription = null,
                                    tint = if (p.granted) GreenAcc else RedAcc,
                                    modifier = Modifier.size(20.dp)
                                )
                                Spacer(Modifier.width(10.dp))
                                Column(Modifier.weight(1f)) {
                                    Text(p.shortName, fontWeight = FontWeight.Bold,
                                        fontSize = 13.sp, color = Color.White)
                                    Text(p.description, fontSize = 11.sp,
                                        color = Color.White.copy(alpha = 0.54f))
                                }
                                Spacer(Modifier.width(8.dp))
                                if (isSpecialUngranted) {
                                    // Open settings button
                                    Surface(
                                        onClick = {
                                            scope.launch {
                                                withContext(Dispatchers.IO) {
                                                    PermissionsRegistry.openSettings(ctx, p.name)
                                                }
                                            }
                                        },
                                        shape = RoundedCornerShape(6.dp),
                                        color = Color(0xFFFFAB40).copy(alpha = 0.2f),
                                        border = BorderStroke(1.dp, Color(0xFFFFAB40).copy(alpha = 0.5f))
                                    ) {
                                        Text("Open",
                                            modifier = Modifier.padding(horizontal = 8.dp, vertical = 4.dp),
                                            color = Color(0xFFFFAB40),
                                            fontSize = 11.sp,
                                            fontWeight = FontWeight.Bold)
                                    }
                                } else {
                                    // API level pill
                                    Surface(
                                        shape = RoundedCornerShape(6.dp),
                                        color = Color.White.copy(alpha = 0.1f)
                                    ) {
                                        Text("API ${p.minApi}",
                                            modifier = Modifier.padding(horizontal = 6.dp, vertical = 2.dp),
                                            color = Color.White.copy(alpha = 0.38f),
                                            fontSize = 10.sp)
                                    }
                                }
                            }
                        }
                    }
                    item { Spacer(Modifier.height(16.dp)) }
                }
            }
        }
    }
}