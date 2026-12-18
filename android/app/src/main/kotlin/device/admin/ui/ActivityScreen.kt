// ActivityScreen.kt — real-time log feed, hotspot toggle + randomize, CM/MS
// daemon mode pill, and send-to-PC input. mirrors Flutter ActivityPage exactly.
package device.admin.ui


import android.content.Context
import androidx.compose.animation.core.*
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.ArrowBack
import androidx.compose.material.icons.rounded.ArrowUpward
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import device.admin.DaemonSocket
import device.admin.HotspotManager
import device.admin.LogStore
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import java.security.MessageDigest

// function:sha512 — hashes input string with SHA-512, returns hex string. calls: MessageDigest.
private fun sha512(input: String): String {
    val bytes = MessageDigest.getInstance("SHA-512").digest(input.toByteArray())
    return bytes.joinToString("") { "%02x".format(it) }
}

// function:ActivityScreen — log feed + hotspot + daemon pill + send input. calls: LogStore, HotspotManager, DaemonSocket.
@Composable
fun ActivityScreen(masterPassword: String, onBack: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val listState = rememberLazyListState()

    // hash once, never store raw password
    val masterHash = remember(masterPassword) { sha512(masterPassword) }

    val messages = remember { mutableStateListOf<String>().also { it.addAll(LogStore.getMessages()) } }
    var hotspotOn by remember { mutableStateOf(HotspotManager.isHotspotOn(context)) }
    var sendMode by remember { mutableStateOf("MS") }
    var inputText by remember { mutableStateOf("") }
    var fillProgress by remember { mutableStateOf(0f) }
    var isLongPressing by remember { mutableStateOf(false) }

    // subscribe to LogStore live updates
    DisposableEffect(Unit) {
        val cb: (String) -> Unit = { msg ->
            messages.add(msg)
            if (messages.size > 300) messages.removeAt(0)
        }
        LogStore.addListener(cb)
        onDispose { LogStore.removeListener(cb) }
    }

    // auto-scroll on new message
    LaunchedEffect(messages.size) {
        if (messages.isNotEmpty()) listState.animateScrollToItem(messages.size - 1)
    }

    // long-press fill animation for hotspot randomize
    LaunchedEffect(isLongPressing) {
        if (isLongPressing) {
            fillProgress = 0f
            val steps = 80
            repeat(steps) {
                if (!isLongPressing) { fillProgress = 0f; return@LaunchedEffect }
                fillProgress += 1f / steps
                delay(50)
            }
            if (isLongPressing) {
                HotspotManager.randomize(masterHash)
                delay(300)
                fillProgress = 0f
                isLongPressing = false
            }
        } else {
            fillProgress = 0f
        }
    }

    fun sendMessage() {
        val text = inputText.trim()
        if (text.isEmpty()) return
        messages.add("→ $text")
        inputText = ""
        scope.launch {
            val socket = if (sendMode == "CM") DaemonSocket.sendCommand(text)
                         else DaemonSocket.sendMessage(text)
            if (!socket) messages.add("💀 send failed")
        }
    }

    Column(
        modifier = Modifier.fillMaxSize().background(DarkBg)
    ) {
        // header
        Row(
            modifier = Modifier.padding(horizontal = 16.dp, vertical = 12.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            IconButton(
                onClick = onBack,
                modifier = Modifier.size(36.dp).background(CardBg, RoundedCornerShape(10.dp))
            ) {
                Icon(Icons.Rounded.ArrowBack, contentDescription = null, tint = Color.White, modifier = Modifier.size(18.dp))
            }
            Spacer(Modifier.width(12.dp))
            Text("Activity", color = Color.White, fontSize = 20.sp, fontWeight = FontWeight.Bold)
            Spacer(Modifier.weight(1f))
            // Clear button
            TextButton(
                onClick = { messages.clear(); LogStore.clear() },
                modifier = Modifier.background(CardBg, RoundedCornerShape(10.dp)),
                border = androidx.compose.foundation.BorderStroke(1.dp, RedAcc)
            ) { Text("Clear", color = Color(0xFFAAAAAA), fontSize = 12.sp, fontWeight = FontWeight.Bold) }
        }

        // log panel
        Box(
            modifier = Modifier
                .weight(1f)
                .padding(horizontal = 16.dp, vertical = 8.dp)
                .background(Color.Black, RoundedCornerShape(20.dp))
        ) {
            LazyColumn(
                state = listState,
                modifier = Modifier.fillMaxSize().padding(12.dp)
            ) {
                items(messages) { msg ->
                    Row(
                        modifier = Modifier.padding(bottom = 4.dp),
                        verticalAlignment = Alignment.Top
                    ) {
                        Box(
                            modifier = Modifier
                                .padding(top = 5.dp)
                                .size(6.dp)
                                .background(Color(0xFF69FF47), CircleShape)
                        )
                        Spacer(Modifier.width(8.dp))
                        Text(
                            text = msg,
                            color = Color(0xFFCCCCCC),
                            fontSize = 12.sp,
                            lineHeight = 17.sp,
                            fontFamily = androidx.compose.ui.text.font.FontFamily.Monospace
                        )
                    }
                }
            }
        }

        // hotspot + mode pill row
        Row(
            modifier = Modifier.padding(horizontal = 16.dp, vertical = 0.dp),
        ) {
            // hotspot button
            Box(
                modifier = Modifier
                    .weight(1f)
                    .height(52.dp)
                    .background(CardBg, RoundedCornerShape(14.dp))
                    .border(1.dp, Color.White.copy(alpha = 0.24f), RoundedCornerShape(14.dp))
            ) {
                // fill progress overlay
                if (fillProgress > 0f) {
                    Box(
                        modifier = Modifier
                            .fillMaxHeight()
                            .fillMaxWidth(fillProgress)
                            .background(CyanAccent.copy(alpha = 0.25f), RoundedCornerShape(14.dp))
                    )
                }
                Box(
                    modifier = Modifier
                        .fillMaxSize()
                        .pointerInput(Unit) {
                            detectHorizontalDragGestures(
                                onDragEnd = { isLongPressing = false },
                                onDragCancel = { isLongPressing = false },
                                onHorizontalDrag = { _, _ -> }
                            )
                        },
                    contentAlignment = Alignment.Center
                ) {
                    // tap = toggle, long press handled via button
                    Button(
                        onClick = { HotspotManager.toggle(context); hotspotOn = !hotspotOn },
                        modifier = Modifier.fillMaxSize(),
                        shape = RoundedCornerShape(14.dp),
                        colors = ButtonDefaults.buttonColors(containerColor = Color.Transparent),
                        contentPadding = PaddingValues(0.dp),
                        elevation = null
                    ) {
                        Text(
                            if (hotspotOn) "Hotspot ON" else "Hotspot",
                            color = if (hotspotOn) Color(0xFF69FF47) else CyanAccent,
                            fontWeight = FontWeight.Bold,
                            fontSize = 14.sp
                        )
                    }
                }
            }

            Spacer(Modifier.width(10.dp))

            // CM/MS pill
            Box(Modifier.align(Alignment.CenterVertically)) {
                ModePill(mode = sendMode, onModeChange = { sendMode = it })
            }
        }

        Spacer(Modifier.height(10.dp))

        // send input
        Text(
            "Send to PC",
            color = Color(0xFF888888),
            fontSize = 12.sp,
            fontWeight = FontWeight.SemiBold,
            modifier = Modifier.padding(start = 20.dp, bottom = 6.dp)
        )
        Row(
            modifier = Modifier
                .padding(horizontal = 16.dp)
                .padding(bottom = 16.dp)
                .background(CardBg, RoundedCornerShape(24.dp))
                .border(1.dp, Color.White.copy(alpha = 0.24f), RoundedCornerShape(24.dp)),
            verticalAlignment = Alignment.CenterVertically
        ) {
            TextField(
                value = inputText,
                onValueChange = { inputText = it },
                placeholder = { Text("Message…", color = Color(0xFF666666), fontSize = 13.sp) },
                modifier = Modifier.weight(1f),
                colors = TextFieldDefaults.colors(
                    focusedContainerColor = Color.Transparent,
                    unfocusedContainerColor = Color.Transparent,
                    focusedIndicatorColor = Color.Transparent,
                    unfocusedIndicatorColor = Color.Transparent
                ),
                textStyle = androidx.compose.ui.text.TextStyle(color = Color.White, fontSize = 14.sp),
                keyboardOptions = androidx.compose.foundation.text.KeyboardOptions(imeAction = androidx.compose.ui.text.input.ImeAction.Send),
                keyboardActions = androidx.compose.foundation.text.KeyboardActions(onSend = { sendMessage() })
            )
            IconButton(
                onClick = { sendMessage() },
                modifier = Modifier
                    .padding(end = 6.dp)
                    .size(40.dp)
                    .background(CyanAccent, CircleShape)
            ) {
                Icon(Icons.Rounded.ArrowUpward, contentDescription = null, tint = Color.Black, modifier = Modifier.size(20.dp))
            }
        }
    }
}

// function:ModePill — CM/MS pill that follows the finger then snaps to the nearest side, taps work too. calls: onModeChange.
@Composable
fun ModePill(mode: String, onModeChange: (String) -> Unit) {
    val isCm = mode == "CM"
    val dragFrac = remember { mutableStateOf<Float?>(null) }
    val thumbOffset by animateFloatAsState(
        targetValue = dragFrac.value ?: (if (isCm) 0f else 1f),
        animationSpec = if (dragFrac.value != null) snap() else tween(durationMillis = 250),
        label = "pillThumb"
    )
    BoxWithConstraints(
        Modifier.width(160.dp).height(36.dp)
            .border(1.dp, Color.White.copy(alpha = 0.24f), RoundedCornerShape(20.dp))
            .background(Color(0xFF1A1A1A), RoundedCornerShape(20.dp))
            .padding(3.dp)
            .pointerInput(mode) {
                detectHorizontalDragGestures(
                    onDragStart = { dragFrac.value = if (isCm) 0f else 1f },
                    onHorizontalDrag = { _, dragAmount ->
                        dragFrac.value = ((dragFrac.value ?: 0f) + dragAmount / (size.width / 2f)).coerceIn(0f, 1f)
                    },
                    onDragEnd = {
                        onModeChange(if ((dragFrac.value ?: 0f) > 0.5f) "MS" else "CM")
                        dragFrac.value = null
                    },
                    onDragCancel = { dragFrac.value = null }
                )
            }
    ) {
        val halfWidthDp = maxWidth / 2
        Box(
            Modifier
                .offset(x = halfWidthDp * thumbOffset)
                .fillMaxWidth(0.5f).fillMaxHeight()
                .background(CyanAccent, RoundedCornerShape(17.dp))
        )
        Row(Modifier.fillMaxSize()) {
            listOf("CM", "MS").forEachIndexed { i, label ->
                val active = (i == 0) == isCm
                Box(
                    Modifier.weight(1f).fillMaxHeight().clickable { onModeChange(if (i == 0) "CM" else "MS") },
                    contentAlignment = Alignment.Center
                ) {
                    Text(label, color = if (active) Color.Black else Color.White.copy(alpha = 0.54f),
                        fontSize = 13.sp, fontWeight = FontWeight.Bold)
                }
            }
        }
    }
}