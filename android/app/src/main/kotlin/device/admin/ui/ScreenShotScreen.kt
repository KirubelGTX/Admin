// ScreenShotScreen.kt — read-only status cards for screenshot restriction,
// clipboard hook and focus injection hooks. Each shows ENABLED / NOT ENABLED
// based on whether the matching .so is loaded in system_server. No toggling.
// All logic lives in ScreenShot.kt.
package device.admin.ui

import androidx.compose.foundation.border
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import device.admin.ScreenShot
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

// function:ScreenShotScreen — root composable, owns both feature states + scaffold. calls: ScreenShotCard, refresh, enable.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun ScreenShotScreen(onBack: () -> Unit) {
    val scope   = rememberCoroutineScope()
    val snackbar = remember { SnackbarHostState() }

    var loading              by remember { mutableStateOf(true) }
    var restrictionEnabled   by remember { mutableStateOf(false) }
    var clipHookEnabled      by remember { mutableStateOf(false) }
    var focusEnabled         by remember { mutableStateOf(false) }

    // function:refresh — bg re-read of both flags from ScreenShot.statusMap. calls: ScreenShot.refreshState.
    fun refresh() {
        scope.launch {
            loading = true
            withContext(Dispatchers.IO) { ScreenShot.refreshState() }
            val status = ScreenShot.statusMap()
            restrictionEnabled = status["restriction"] == true
            clipHookEnabled    = status["cliphook"]    == true
            focusEnabled       = status["focus"]       == true
            loading = false
        }
    }

    LaunchedEffect(Unit) { refresh() }

    Scaffold(
        containerColor = DarkBg,

        topBar = {
            TopAppBar(
                title = { Text("Screenshot", fontWeight = FontWeight.Bold) },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.Default.ArrowBack, null, tint = Color.White)
                    }
                },
                colors = TopAppBarDefaults.topAppBarColors(
                    containerColor    = DarkBg,
                    titleContentColor = Color.White
                )
            )
        }
    ) { padding ->
        Box(Modifier.fillMaxSize().padding(padding)) {
            if (loading) {
                CircularProgressIndicator(color = CyanAccent, modifier = Modifier.align(Alignment.Center))
            } else {
                Column(Modifier.fillMaxSize().padding(20.dp)) {
                    // function:RestrictionCard — read-only status card for FLAG_SECURE bypass. calls: nothing.
                    ScreenShotCard(
                        icon        = Icons.Default.LockOpen,
                        title       = "Restrictions",
                        description = "Allow screenshots in apps that block them (FLAG_SECURE bypass)",
                        enabled     = restrictionEnabled
                    )
                    Spacer(Modifier.height(16.dp))
                    // function:ClipboardCard — read-only status card for clipboard hook. calls: nothing.
                    ScreenShotCard(
                        icon        = Icons.Default.ContentCopy,
                        title       = "CLIPBOARD",
                        description = "allow admin to receive clipboard event and data",
                        enabled     = clipHookEnabled
                    )
                    Spacer(Modifier.height(16.dp))
                    // function:FocusCard — read-only status card for focus injection hook. calls: nothing.
                    ScreenShotCard(
                        icon        = Icons.Default.CenterFocusStrong,
                        title       = "FOCUS INJECTION",
                        description = "allows admin to receive app focus events",
                        enabled     = focusEnabled
                    )
                }
            }
        }
    }
}

// function:ScreenShotCard — read-only card: green check+ENABLED or NOT ENABLED box. calls: nothing.
@Composable
fun ScreenShotCard(
    icon:        ImageVector,
    title:       String,
    description: String,
    enabled:     Boolean,
) {
    val borderColor = if (enabled) GreenAcc.copy(alpha = 0.5f) else Color.White.copy(alpha = 0.12f)
    Surface(
        modifier = Modifier
            .fillMaxWidth()
            .border(1.dp, borderColor, RoundedCornerShape(16.dp)),
        color  = Color(0xFF1A1A1A),
        shape  = RoundedCornerShape(16.dp)
    ) {
        Column(Modifier.padding(20.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Icon(
                    if (enabled) Icons.Default.CheckCircle else icon,
                    contentDescription = null,
                    tint   = if (enabled) GreenAcc else CyanAccent,
                    modifier = Modifier.size(28.dp)
                )
                Spacer(Modifier.width(12.dp))
                Text(title, color = Color.White, fontSize = 18.sp, fontWeight = FontWeight.Bold)
            }
            Spacer(Modifier.height(10.dp))
            Text(description, color = Color.White.copy(alpha = 0.54f), fontSize = 13.sp, lineHeight = 18.sp)
            Spacer(Modifier.height(16.dp))
            Box(Modifier.fillMaxWidth().height(48.dp), contentAlignment = Alignment.Center) {
                if (enabled) {
                    Box(
                        Modifier
                            .fillMaxSize()
                            .border(1.dp, GreenAcc.copy(alpha = 0.4f), RoundedCornerShape(12.dp)),
                        contentAlignment = Alignment.Center
                    ) {
                        Text("ENABLED", color = GreenAcc, fontWeight = FontWeight.Bold, letterSpacing = 1.2.sp)
                    }
                } else {
                    Box(
                        Modifier
                            .fillMaxSize()
                            .border(1.dp, Color.White.copy(alpha = 0.2f), RoundedCornerShape(12.dp)),
                        contentAlignment = Alignment.Center
                    ) {
                        Text("NOT ENABLED", color = Color.White.copy(alpha = 0.54f), fontWeight = FontWeight.Bold, letterSpacing = 1.2.sp)
                    }
                }
            }
        }
    }
}