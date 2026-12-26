// TerminalScreen.kt — in-app root/system terminal. sends commands via
// MainActivity.execAs, shows history with mode badge + output. mirrors Flutter TerminalPage.
package device.admin.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.snap
import androidx.compose.animation.core.tween
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.ArrowBack
import androidx.compose.material.icons.rounded.DeleteOutline
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import device.admin.MainActivity
import kotlinx.coroutines.launch

data class HistoryEntry(val mode: String, val cmd: String, val output: String)

// function:TerminalPill — sliding Root/System pill, red thumb for root, cyan for system. calls: onMode.
@Composable
fun TerminalPill(mode: String, onMode: (String) -> Unit) {
    val isRoot = mode == "root"
    val dragFrac = remember { mutableStateOf<Float?>(null) }
    val thumbOffset by animateFloatAsState(
        targetValue = dragFrac.value ?: (if (isRoot) 0f else 1f),
        animationSpec = if (dragFrac.value != null) snap() else tween(durationMillis = 250),
        label = "termPillThumb"
    )
    val thumbColor = if (isRoot) Color(0xFFFF5252) else CyanAccent
    Box(
        Modifier.width(160.dp).height(36.dp)
            .border(1.dp, Color.White.copy(alpha = 0.24f), RoundedCornerShape(20.dp))
            .background(Color(0xFF1A1A1A), RoundedCornerShape(20.dp))
            .padding(3.dp)
            .pointerInput(mode) {
                detectHorizontalDragGestures(
                    onDragStart = { dragFrac.value = if (isRoot) 0f else 1f },
                    onHorizontalDrag = { _, dragAmount ->
                        dragFrac.value = ((dragFrac.value ?: 0f) + dragAmount / (size.width / 2f)).coerceIn(0f, 1f)
                    },
                    onDragEnd = {
                        onMode(if ((dragFrac.value ?: 0f) > 0.5f) "system" else "root")
                        dragFrac.value = null
                    },
                    onDragCancel = { dragFrac.value = null }
                )
            }
    ) {
        Box(
            Modifier
                .offset(x = 77.dp * thumbOffset)
                .width(77.dp).fillMaxHeight()
                .background(thumbColor, RoundedCornerShape(17.dp))
        )
        Row(Modifier.fillMaxSize()) {
            listOf("root" to "Root", "system" to "System").forEach { (value, label) ->
                val active = mode == value
                Box(
                    Modifier.weight(1f).fillMaxHeight().clickable { onMode(value) },
                    contentAlignment = Alignment.Center
                ) {
                    Text(label, color = if (active) Color.Black else Color.White.copy(alpha = 0.54f),
                        fontSize = 13.sp, fontWeight = FontWeight.Bold)
                }
            }
        }
    }
}

// function:TerminalScreen — root/system terminal with mode chips, history, and command input. calls: MainActivity.execAs.
@Composable
fun TerminalScreen(onBack: () -> Unit) {
    val history = remember { mutableStateListOf<HistoryEntry>() }
    var mode by remember { mutableStateOf("root") }
    var input by remember { mutableStateOf("") }
    var running by remember { mutableStateOf(false) }
    val listState = rememberLazyListState()
    val scope = rememberCoroutineScope()

    fun run() {
        val cmd = input.trim()
        if (cmd.isEmpty() || running) return
        input = ""
        running = true
        scope.launch {
            val output = kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) {
                MainActivity.execAs(cmd, mode)
            }
            history.add(HistoryEntry(mode, cmd, output))
            running = false
            if (history.isNotEmpty()) listState.animateScrollToItem(history.size - 1)
        }
    }

    Column(modifier = Modifier.fillMaxSize().background(DarkBg).imePadding()) {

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
            Text("Terminal", color = CyanAccent, fontSize = 20.sp, fontWeight = FontWeight.Bold)
            Spacer(Modifier.weight(1f))
            // mode pill
            TerminalPill(mode) { mode = it }
            IconButton(onClick = { history.clear() }) {
                Icon(Icons.Rounded.DeleteOutline, contentDescription = null, tint = Color.White.copy(alpha = 0.38f))
            }
        }

        // history
        Box(modifier = Modifier.weight(1f)) {
            if (history.isEmpty()) {
                Box(modifier = Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
                    Text("Type a command below", color = Color.White.copy(alpha = 0.24f))
                }
            } else {
                LazyColumn(
                    state = listState,
                    modifier = Modifier.fillMaxSize(),
                    contentPadding = PaddingValues(12.dp)
                ) {
                    itemsIndexed(history) { _, entry ->
                        val modeColor = if (entry.mode == "root") Color(0xFFFF5252) else CyanAccent
                        Column(modifier = Modifier.padding(bottom = 12.dp)) {
                            Row(verticalAlignment = Alignment.CenterVertically) {
                                Box(
                                    modifier = Modifier
                                        .background(modeColor.copy(alpha = 0.2f), RoundedCornerShape(4.dp))
                                        .padding(horizontal = 6.dp, vertical = 2.dp)
                                ) {
                                    Text(entry.mode, color = modeColor, fontSize = 10.sp, fontWeight = FontWeight.Bold)
                                }
                                Spacer(Modifier.width(8.dp))
                                Text("$ ${entry.cmd}", color = Color.White.copy(alpha = 0.7f),
                                    fontFamily = FontFamily.Monospace, fontSize = 12.sp)
                            }
                            Spacer(Modifier.height(4.dp))
                            Box(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .background(Color.Black, RoundedCornerShape(6.dp))
                                    .padding(8.dp)
                            ) {
                                SelectionContainer {
                                    Text(entry.output, color = Color(0xFF69FF47),
                                        fontFamily = FontFamily.Monospace, fontSize = 11.sp)
                                }
                            }
                        }
                    }
                }
            }
        }

        // input row
        Row(
            modifier = Modifier.padding(start = 12.dp, end = 12.dp, bottom = 12.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            OutlinedTextField(
                value = input,
                onValueChange = { input = it },
                placeholder = { Text("$ type command...", color = Color.White.copy(alpha = 0.24f), fontSize = 12.sp) },
                modifier = Modifier.weight(1f),
                textStyle = androidx.compose.ui.text.TextStyle(
                    fontFamily = FontFamily.Monospace, fontSize = 13.sp, color = Color.White),
                keyboardOptions = KeyboardOptions(imeAction = ImeAction.Send),
                keyboardActions = KeyboardActions(onSend = { run() }),
                colors = OutlinedTextFieldDefaults.colors(
                    unfocusedBorderColor = Color.White.copy(alpha = 0.12f),
                    focusedBorderColor = CyanAccent,
                ),
                shape = RoundedCornerShape(24.dp),
                singleLine = true
            )
            Spacer(Modifier.width(8.dp))
            Box(
                modifier = Modifier
                    .size(42.dp)
                    .background(if (running) Color.White.copy(0.1f) else CyanAccent, RoundedCornerShape(10.dp)),
                contentAlignment = Alignment.Center
            ) {
                if (running) {
                    CircularProgressIndicator(color = CyanAccent, modifier = Modifier.size(18.dp), strokeWidth = 2.dp)
                } else {
                    IconButton(onClick = { run() }) {
                        Icon(Icons.Rounded.PlayArrow, contentDescription = null, tint = Color.Black, modifier = Modifier.size(18.dp))
                    }
                }
            }
        }
    }
}