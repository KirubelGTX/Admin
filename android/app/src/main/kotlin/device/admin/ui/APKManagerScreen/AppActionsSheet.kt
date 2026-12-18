// AppActionsSheet.kt — long-press bottom sheet with all actions for one app.
// Shows install path + data paths, list actions, lock, volume, auto-kill, protection, backup, restore.
// Opens the small dialogs and sheets that have their own files.
// Used by AppTile.kt.

package device.admin.ui

import android.content.Context
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import device.admin.AppVolume
import device.admin.AutoKill
import device.admin.Blacklist
import device.admin.Greylist
import device.admin.Imprisoned
import device.admin.Locked
import device.admin.Protection
import device.admin.Redlist
import device.admin.Scanner
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

// function:AppActionsSheet — bottom sheet with all actions for one app. calls: SignalSheet, VolumeDialog, AutoKillDialog, DependenciesSheet, BackupDialog, ZipPickerDialog, RestoreConfirmDialog, RestoreDialog.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun AppActionsSheet(
    app: Scanner.AppEntry,
    ctx: Context,
    maxVolume: Int,
    onDismiss: () -> Unit,
    onSnack: (String) -> Unit,
    onReload: () -> Unit
) {
    val scope = rememberCoroutineScope()
    var showSignal by remember { mutableStateOf(false) }
    var showVolume by remember { mutableStateOf(false) }
    var showAutoKill by remember { mutableStateOf(false) }
    var showDeps by remember { mutableStateOf(false) }
    var dataPaths by remember { mutableStateOf<List<String>>(emptyList()) }
    var showBackup by remember { mutableStateOf(false) }
    var showZipPicker by remember { mutableStateOf(false) }
    var pickedZip by remember { mutableStateOf<String?>(null) }
    var restoreZip by remember { mutableStateOf<String?>(null) }

    LaunchedEffect(app.packageName) {
        withContext(Dispatchers.IO) {
            val p = app.packageName
            val all = listOf("/data/data/$p", "/data/user_de/0/$p", "/sdcard/Android/data/$p", "/sdcard/Android/obb/$p", "/sdcard/Android/media/$p")
            val r = device.admin.Shell.cmd(all.joinToString("; ") { "[ -e $it ] && echo $it" }).exec()
            dataPaths = r.out.map { it.trim() }.filter { it.isNotEmpty() }
        }
    }

    val pkg = app.packageName
    val name = app.label
    val pid = app.pid ?: -1
    val running = app.running
    val isBlack = Blacklist.apps.contains(pkg)
    val isGrey = Greylist.apps.contains(pkg)
    val isLocked = Locked.apps.contains(pkg)
    val isImprisoned = Imprisoned.apps.contains(pkg)
    val isRed = Redlist.apps.contains(pkg)
    val isProtected = Protection.apps.contains(pkg)
    val currentVolume = AppVolume.map[pkg]
    val currentAutoKill = AutoKill.map[pkg]

    if (showSignal) {
        SignalSheet(pid = pid, name = name, ctx = ctx, onDismiss = { showSignal = false }, onSnack = onSnack, onReload = onReload)
        return
    }
    if (showVolume) {
        VolumeDialog(pkg = pkg, name = name, currentVolume = currentVolume, maxVolume = maxVolume, onDismiss = { showVolume = false }, onSnack = onSnack, onReload = onReload)
        return
    }
    if (showAutoKill) {
        AutoKillDialog(pkg = pkg, name = name, currentSeconds = currentAutoKill, onDismiss = { showAutoKill = false }, onSnack = onSnack, onReload = onReload)
        return
    }
    if (showBackup) {
        BackupDialog(pkg = pkg, name = name, paths = dataPaths, onDismiss = { showBackup = false })
        return
    }
    if (showZipPicker) {
        ZipPickerDialog(onPick = { showZipPicker = false; pickedZip = it }, onDismiss = { showZipPicker = false })
        return
    }
    val pz = pickedZip
    if (pz != null) {
        RestoreConfirmDialog(name = name, zipPath = pz, onConfirm = { restoreZip = pz; pickedZip = null }, onDismiss = { pickedZip = null })
        return
    }
    val rz = restoreZip
    if (rz != null) {
        RestoreDialog(pkg = pkg, name = name, apkPath = app.path, uid = app.uid, zipPath = rz, onDismiss = { restoreZip = null })
        return
    }
    if (showDeps) {
        DependenciesSheet(pkg = pkg, name = name, ctx = ctx, onDismiss = { showDeps = false }, onSnack = onSnack)
        return
    }

    ModalBottomSheet(onDismissRequest = onDismiss, containerColor = CardBg) {
        Column(modifier = Modifier.padding(bottom = 24.dp)) {
            HideBarsInDialog()
            Text(
                "$name  (pid $pid, uid ${app.uid})",
                color = Color.White, fontWeight = FontWeight.Bold,
                modifier = Modifier.padding(horizontal = 16.dp, vertical = 8.dp)
            )
            Text(app.path, color = Color.Gray, fontSize = 11.sp, modifier = Modifier.padding(horizontal = 16.dp))
            dataPaths.forEach { Text(it, color = Color.Gray, fontSize = 11.sp, modifier = Modifier.padding(horizontal = 16.dp)) }
            if (running) SheetItem("Signal") { showSignal = true }

            // list actions
            when {
                isBlack -> SheetItem("Remove from Blacklist") {
                    scope.launch(Dispatchers.IO) { Blacklist.remove(pkg) }
                    onSnack("$name removed from blacklist"); onReload()
                }
                isGrey -> SheetItem("Remove from Greylist") {
                    scope.launch(Dispatchers.IO) { Greylist.remove(pkg) }
                    onSnack("$name removed from greylist"); onReload()
                }
                !isRed && !isImprisoned -> {
                    SheetItem("Add to Blacklist") {
                        scope.launch(Dispatchers.IO) { Blacklist.add(pkg) }
                        onSnack("$name added to blacklist"); onReload()
                    }
                    SheetItem("Add to Greylist") {
                        scope.launch(Dispatchers.IO) { Greylist.add(pkg) }
                        onSnack("$name added to greylist"); onReload()
                    }
                    SheetItem("Imprison") {
                        scope.launch(Dispatchers.IO) { Imprisoned.imprison(pkg) }
                        onSnack("$name imprisoned"); onReload()
                    }
                }
            }

            if (isRed) {
                SheetItem("Remove from Redlist") {
                    scope.launch(Dispatchers.IO) { Redlist.remove(ctx, pkg) }
                    onSnack("$name removed from redlist"); onReload()
                }
            } else if (!isBlack && !isGrey && !isImprisoned) {
                SheetItem("Add to Redlist") {
                    scope.launch(Dispatchers.IO) { Redlist.add(ctx, pkg) }
                    onSnack("$name added to redlist"); onReload()
                }
            }

            if ((isBlack || isGrey || isRed)) {
                SheetItem(if (isLocked) "Unlock" else "Lock") {
                    scope.launch(Dispatchers.IO) {
                        if (isLocked) Locked.unlock(pkg) else Locked.lock(pkg)
                    }
                    onSnack(if (isLocked) "$name unlocked" else "$name locked"); onReload()
                }
            }

            if (dataPaths.isNotEmpty()) SheetItem("Backup data") { showBackup = true }
            SheetItem("Restore data") { showZipPicker = true }
            SheetItem("Dependencies") { showDeps = true }
            SheetItem("Volume  •  ${currentVolume?.toString() ?: "off"}") { showVolume = true }
            SheetItem("Auto-Kill  •  ${currentAutoKill?.let { formatDuration(it) } ?: "off"}") { showAutoKill = true }
            SheetItem("Protection  •  ${if (isProtected) "on" else "off"}") {
                scope.launch(Dispatchers.IO) {
                    if (isProtected) Protection.remove(pkg) else Protection.add(pkg)
                }
                onSnack(if (isProtected) "$name protection off" else "$name protection on"); onReload()
            }
        }
    }
}