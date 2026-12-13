// SOCScreen.kt — SOC Tweaker UI. Collapsing appbar with glowing cyan orb.
// Live snapshot chips for Governor/GPU DVFS/PPM. Cards for CPU/PPM,
// GPU/Mali-G52, and DRAM/DVFSRC. All tweaks fire-and-forget via SOCTweaker.
// Snapshot fetched on launch. All logic lives in SOCTweaker.kt.
package device.admin.ui

import androidx.compose.animation.core.*
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.basicMarquee
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.ArrowBack
import androidx.compose.material.icons.rounded.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import device.admin.SOCTweaker
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

private val SocBg      = Color(0xFF080810)
private val SocCard    = Color(0xFF0F0F1E)
private val PurpleAcc  = Color(0xFFCE93D8)
private val TealAcc    = Color(0xFF64FFDA)

private val AmberAcc   = Color(0xFFFFD740)
private val BlueAcc    = Color(0xFF82B1FF)

// function:SOCScreen — root composable, owns all state + scroll + scaffold. calls: LiveDashboard, CpuCard, GpuCard, DramCard.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun SOCScreen(onBack: () -> Unit) {
    val scope    = rememberCoroutineScope()
    val scroll   = rememberScrollState()
    val snackbar = remember { SnackbarHostState() }

    var snapshot        by remember { mutableStateOf<Map<String, Any>>(emptyMap()) }
    var loadingSnapshot by remember { mutableStateOf(true) }
    var ppmEnabled      by remember { mutableStateOf(true) }
    var cpuGovernor     by remember { mutableStateOf("schedutil") }
    var gpuDvfsEnabled  by remember { mutableStateOf(true) }
    var activeGpuBtn    by remember { mutableStateOf<String?>(null) }
    var activeVcoreBtn  by remember { mutableStateOf<String?>(null) }

    // glow animation 0.3 → 1.0 infinite
    val glowAnim by rememberInfiniteTransition(label = "glow").animateFloat(
        initialValue = 0.3f, targetValue = 1.0f,
        animationSpec = infiniteRepeatable(tween(2000, easing = EaseInOut), RepeatMode.Reverse),
        label = "glowVal"
    )

    // function:fetchSnapshot — bg fetch of full SOC snapshot, updates all state. calls: SOCTweaker.getFullSnapshot.
    fun fetchSnapshot() {
        scope.launch {
            loadingSnapshot = true
            val raw = withContext(Dispatchers.IO) { SOCTweaker.getFullSnapshot() }
            snapshot = raw
            ppmEnabled = raw["ppm_enabled"]?.toString() == "1"
            val gov = raw["governor"]?.toString()
            if (!gov.isNullOrEmpty() && gov != "—") cpuGovernor = gov
            @Suppress("UNCHECKED_CAST")
            val gpuMap = raw["gpu"] as? Map<String, String>
            gpuDvfsEnabled = gpuMap?.get("dvfs_enabled")?.toString() == "1"
            loadingSnapshot = false
        }
    }

    // function:apply — fire-and-forget soc op, shows snackbar. calls: SOCTweaker methods.
    fun apply(block: suspend () -> Unit) {
        scope.launch {
            launch { snackbar.showSnackbar("⚡ Applying...", duration = SnackbarDuration.Indefinite) }; launch { delay(500); snackbar.currentSnackbarData?.dismiss() }
            runCatching { withContext(Dispatchers.IO) { block() } }
                .onFailure { snackbar.showSnackbar("❌ Failed: ${it.message}") }
        }
    }

    LaunchedEffect(Unit) { fetchSnapshot() }

    // collapse ratio for orb slide-out
    val collapseRange = 140f - 64f
    val scrolled      = scroll.value.toFloat().coerceIn(0f, collapseRange)
    val orbAlpha      = ((1f - scrolled / collapseRange - 0.3f) / 0.7f).coerceIn(0f, 1f)
    val orbOffsetX    = (1f - orbAlpha) * -60f

    Scaffold(
        containerColor = SocBg,
        snackbarHost   = { SnackbarHost(snackbar) },
    ) { padding ->
        Column(Modifier.fillMaxSize().padding(padding)) {

            // ── collapsing header ──
            Box(
                Modifier.fillMaxWidth()
                    .height((140f - scrolled.coerceAtMost(140f - 64f)).dp)
                    .background(
                        Brush.linearGradient(listOf(Color(0xFF0D0D1F), SocBg))
                    )
            ) {
                // faint memory icon bg
                Icon(Icons.Rounded.Memory, contentDescription = null,
                    tint = CyanAccent.copy(alpha = 0.07f),
                    modifier = Modifier.size(160.dp).align(Alignment.TopEnd))
                // back button
                IconButton(onClick = onBack, modifier = Modifier.align(Alignment.TopStart).padding(4.dp)) {
                    Icon(Icons.Default.ArrowBack, null, tint = Color.White.copy(alpha = 0.7f))
                }
                // title row with orb
                Row(
                    Modifier.align(Alignment.BottomStart).padding(start = 16.dp, bottom = 14.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    // glowing orb
                    Box(
                        Modifier
                            .alpha(orbAlpha)
                            .offset(x = orbOffsetX.dp)
                            .size(10.dp)
                            .background(CyanAccent, CircleShape)
                    )
                    Spacer(Modifier.width(10.dp))
                    Text("SOC Tweaker", color = Color.White,
                        fontSize = 20.sp, fontWeight = FontWeight.ExtraBold,
                        letterSpacing = 0.5.sp)
                }
            }

            // ── scrollable body ──
            Column(
                Modifier
                    .weight(1f)
                    .verticalScroll(scroll)
                    .padding(horizontal = 16.dp)
                    .padding(bottom = 100.dp)
            ) {
                Spacer(Modifier.height(16.dp))

                // function:LiveDashboard — snapshot chip row with glow border. calls: snapshot state.
                SocGlowCard(glowColor = CyanAccent) {
                    Column(Modifier.padding(16.dp)) {
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Box(Modifier.size(7.dp).background(
                                GreenAcc.copy(alpha = glowAnim), CircleShape))
                            Spacer(Modifier.width(8.dp))
                            Text("SNAPSHOT", color = CyanAccent, fontSize = 11.sp,
                                fontWeight = FontWeight.ExtraBold, letterSpacing = 2.sp)
                            Spacer(Modifier.weight(1f))
                            Text("tap ↺ to refresh", color = Color.White.copy(alpha = 0.3f), fontSize = 10.sp)
                        }
                        Spacer(Modifier.height(14.dp))
                        if (loadingSnapshot) {
                            CircularProgressIndicator(color = CyanAccent, strokeWidth = 2.dp,
                                modifier = Modifier.size(20.dp).padding(8.dp))
                        } else {
                            @Suppress("UNCHECKED_CAST")
                            val gpuMap = snapshot["gpu"] as? Map<String, String>
                            val governor = snapshot["governor"]?.toString() ?: "—"
                            val gpuDvfs  = gpuMap?.get("dvfs_enabled")?.toString() ?: "—"
                            val ppmVal   = snapshot["ppm_enabled"]?.toString() ?: "—"
                            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                SocChip("Governor", governor,          TealAcc,  Icons.Rounded.Tune)
                                SocChip("GPU DVFS", if (gpuDvfs == "1") "ON" else if (gpuDvfs == "0") "OFF" else gpuDvfs,
                                    if (gpuDvfs == "1") GreenAcc else RedAcc,   Icons.Rounded.AutoGraph)
                                SocChip("PPM",      if (ppmVal == "1") "ON" else "OFF",
                                    if (ppmVal == "1") GreenAcc else AmberAcc,  Icons.Rounded.Policy)
                            }
                        }
                    }
                }

                Spacer(Modifier.height(20.dp))
                SocSectionLabel("🧠 CPU / PPM")
                Spacer(Modifier.height(10.dp))

                // function:CpuCard — PPM toggle + governor chips. calls: SOCTweaker.setPpmEnabled, SOCTweaker.setGovernor.
                SocGlowCard(glowColor = CyanAccent) {
                    Column(Modifier.padding(vertical = 8.dp)) {
                        SocToggleRow(
                            title    = "PPM (MediaTek Power Manager)",
                            subtitle = "When OFF: MTK stops interfering with your governor.\nMore perf, more heat, more drain.",
                            value    = ppmEnabled, color = CyanAccent,
                            onChanged = { v ->
                                ppmEnabled = v
                                apply { SOCTweaker.setPpmEnabled(v) }
                            }
                        )
                        HorizontalDivider(color = Color.White.copy(alpha = 0.08f),
                            modifier = Modifier.padding(horizontal = 16.dp))
                        Column(Modifier.padding(horizontal = 16.dp, vertical = 10.dp)) {
                            Text("CPU Governor (all cores)", color = Color.White.copy(alpha = 0.7f),
                                fontSize = 13.sp, fontWeight = FontWeight.Bold)
                            Spacer(Modifier.height(10.dp))
                            val govs = listOf(
                                "performance" to RedAcc,
                                "schedutil"   to CyanAccent,
                                "powersave"   to BlueAcc,
                                "ondemand"    to AmberAcc
                            )
                            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                                govs.forEach { (g, color) ->
                                    SocChipBtn(
                                        modifier = Modifier.weight(1f),
                                        label    = g,
                                        color    = color,
                                        isActive = cpuGovernor == g,
                                        onClick  = {
                                            cpuGovernor = g
                                            apply { SOCTweaker.setGovernor(g) }
                                        }
                                    )
                                }
                            }
                        }
                        Spacer(Modifier.height(8.dp))
                    }
                }

                Spacer(Modifier.height(24.dp))
                SocSectionLabel("🎮 GPU / Mali-G52")
                Spacer(Modifier.height(10.dp))

                // function:GpuCard — DVFS toggle + Force Max + Unlock buttons. calls: SOCTweaker.setGpuDvfs, forceGpuMax, unlockGpuFreq.
                SocGlowCard(glowColor = PurpleAcc) {
                    Column(Modifier.padding(vertical = 8.dp)) {
                        SocToggleRow(
                            title    = "GPU DVFS (Auto-Scaling)",
                            subtitle = "When OFF: GPU locks to MAX frequency always.\n⚠️ Nuclear option — max heat + drain.",
                            value    = gpuDvfsEnabled, color = PurpleAcc,
                            onChanged = { v ->
                                gpuDvfsEnabled = v
                                apply { SOCTweaker.setGpuDvfs(v) }
                            }
                        )
                        HorizontalDivider(color = Color.White.copy(alpha = 0.08f),
                            modifier = Modifier.padding(horizontal = 16.dp))
                        Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 10.dp, bottom = 6.dp)) {
                            Text("GPU Frequency Control", color = Color.White.copy(alpha = 0.7f),
                                fontSize = 13.sp, fontWeight = FontWeight.Bold)
                            Spacer(Modifier.height(10.dp))
                            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                SocActionBtn("Force Max (1000MHz)", RedAcc,
                                    isActive = activeGpuBtn == "max",
                                    onClick  = { activeGpuBtn = "max"; apply { SOCTweaker.forceGpuMax() } })
                                SocActionBtn("Unlock GPU Freq", GreenAcc,
                                    isActive = activeGpuBtn == "unlock",
                                    onClick  = { activeGpuBtn = "unlock"; apply { SOCTweaker.unlockGpuFreq() } })
                            }
                            Spacer(Modifier.height(6.dp))
                            Text("Force Max locks GPU to 1000MHz. Unlock removes the lock and lets DVFS take over.",
                                color = Color.White.copy(alpha = 0.24f), fontSize = 10.sp, lineHeight = 14.sp)
                        }
                        Spacer(Modifier.height(12.dp))
                    }
                }

                Spacer(Modifier.height(24.dp))
                SocSectionLabel("💾 DRAM / DVFSRC")
                Spacer(Modifier.height(10.dp))

                // function:DramCard — Max/Battery vcore buttons. calls: SOCTweaker.forceVcoreOpp.
                SocGlowCard(glowColor = TealAcc) {
                    Column(Modifier.padding(horizontal = 16.dp, vertical = 16.dp)) {
                        Text("VCORE / DRAM OPP Level", color = Color.White,
                            fontSize = 14.sp, fontWeight = FontWeight.SemiBold)
                        Spacer(Modifier.height(4.dp))
                        Text("Force memory bus + VCORE voltage to a fixed performance level.\n0 = max speed, 255 = auto (recommended for daily use)",
                            color = Color.White.copy(alpha = 0.38f), fontSize = 11.sp, lineHeight = 16.sp)
                        Spacer(Modifier.height(12.dp))
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            SocActionBtn("Max", TealAcc,
                                isActive = activeVcoreBtn == "max",
                                onClick  = {
                                    activeVcoreBtn = "max"
                                    apply { SOCTweaker.forceVcoreOpp(0) }
                                })
                            SocActionBtn("Battery", GreenAcc,
                                isActive = activeVcoreBtn == "battery",
                                onClick  = {
                                    activeVcoreBtn = "battery"
                                    apply { SOCTweaker.forceVcoreOpp(15) }
                                })
                        }
                    }
                }
            }
        }
    }
}

// function:SocGlowCard — dark card container with colored glow border. calls: nothing.
@Composable
fun SocGlowCard(glowColor: Color, content: @Composable () -> Unit) {
    Box(
        Modifier
            .fillMaxWidth()
            .border(1.dp, glowColor.copy(alpha = 0.12f), RoundedCornerShape(20.dp))
            .background(SocCard, RoundedCornerShape(20.dp))
    ) { content() }
}

// function:SocSectionLabel — glowing section header with trailing fade line. calls: nothing.
@Composable
fun SocSectionLabel(label: String) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        Text(label, color = Color.White, fontSize = 15.sp,
            fontWeight = FontWeight.ExtraBold, letterSpacing = 0.3.sp)
        Spacer(Modifier.width(10.dp))
        Box(Modifier.weight(1f).height(1.dp).background(
            Brush.horizontalGradient(listOf(Color.White.copy(alpha = 0.12f), Color.Transparent))))
    }
}

// function:SocToggleRow — labeled switch row inside a card. calls: onChanged.
@Composable
fun SocToggleRow(title: String, subtitle: String, value: Boolean, color: Color, onChanged: (Boolean) -> Unit) {
    Row(
        Modifier.padding(horizontal = 16.dp, vertical = 4.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Column(Modifier.weight(1f)) {
            Text(title, color = Color.White, fontSize = 14.sp, fontWeight = FontWeight.SemiBold)
            Spacer(Modifier.height(2.dp))
            Text(subtitle, color = Color.White.copy(alpha = 0.38f), fontSize = 11.sp, lineHeight = 15.sp)
        }
        Switch(
            checked = value, onCheckedChange = onChanged,
            colors = SwitchDefaults.colors(
                checkedThumbColor   = color,
                checkedTrackColor   = color.copy(alpha = 0.25f),
                uncheckedThumbColor = Color.White.copy(alpha = 0.3f),
                uncheckedTrackColor = Color.White.copy(alpha = 0.1f),
            )
        )
    }
}

// function:SocChip — single live stat chip with icon + label + value. calls: nothing.
@Composable
fun SocChip(label: String, value: String, color: Color, icon: ImageVector) {
    Row(
        Modifier
            .border(1.dp, color.copy(alpha = 0.25f), RoundedCornerShape(10.dp))
            .background(color.copy(alpha = 0.08f), RoundedCornerShape(10.dp))
            .padding(horizontal = 10.dp, vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Icon(icon, null, tint = color, modifier = Modifier.size(12.dp))
        Spacer(Modifier.width(5.dp))
        Column {
            Text(label, color = color.copy(alpha = 0.65f), fontSize = 9.sp, letterSpacing = 0.5.sp)
            Text(value, color = color, fontSize = 12.sp, fontWeight = FontWeight.Bold)
        }
    }
}

// function:SocChipBtn — selectable governor chip with active bloom effect. calls: onClick.
@Composable
@OptIn(ExperimentalFoundationApi::class)
fun SocChipBtn(label: String, color: Color, isActive: Boolean, onClick: () -> Unit, modifier: Modifier = Modifier) {
    val bgAlpha     = if (isActive) 0.2f else 0.04f
    val borderAlpha = if (isActive) 1.0f else 0.3f
    val fontWeight  = if (isActive) FontWeight.Bold else FontWeight.Normal
    val textColor   = if (isActive) color else Color.White.copy(alpha = 0.38f)
    Box(
        Modifier
            .then(modifier)
            .border(1.dp, color.copy(alpha = borderAlpha), RoundedCornerShape(8.dp))
            .background(color.copy(alpha = bgAlpha), RoundedCornerShape(8.dp))
            .clickable { onClick() }
            .padding(horizontal = 10.dp, vertical = 8.dp)
    ) {
        Text(label, color = textColor, fontSize = 11.sp, fontWeight = fontWeight, maxLines = 1, softWrap = false, modifier = Modifier.basicMarquee(iterations = Int.MAX_VALUE))
    }
}

// function:SocActionBtn — bloom action button with active glow state. calls: onClick.
@Composable
fun SocActionBtn(label: String, color: Color, isActive: Boolean, onClick: () -> Unit) {
    val bgAlpha     = if (isActive) 0.28f else 0.1f
    val borderWidth = if (isActive) 2.dp else 1.dp
    val borderAlpha = if (isActive) 1.0f else 0.3f
    Box(
        Modifier
            .border(borderWidth, color.copy(alpha = borderAlpha), RoundedCornerShape(10.dp))
            .background(color.copy(alpha = bgAlpha), RoundedCornerShape(10.dp))
            .clickable { onClick() }
            .padding(horizontal = 14.dp, vertical = 8.dp)
    ) {
        Text(label, color = color, fontSize = 12.sp, fontWeight = FontWeight.Bold)
    }
}