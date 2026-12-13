// MainActivity — Compose host for the admin Android app. Caches the singleton
// instance, requests all-files storage access on API 30+, and mounts
// MainScreen() as the root Compose UI. No Flutter, no MethodChannels.
package device.admin

import android.os.Bundle
import android.view.WindowManager
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import device.admin.ui.MainScreen

// class:MainActivity — AppCompatActivity that mounts MainScreen() and exposes execAs/runExec helpers. calls: setContent, MainScreen, Shell.cmd, Runtime.exec.
class MainActivity : ComponentActivity() {

    // object:Companion — holds the static instance + execAs helper. calls: instance.runExec.
    companion object {
        var instance: MainActivity? = null
        var cachedMasterHash: String? = null
        // function:execAs — static convenience that runs a shell command via the singleton instance's runExec. calls: instance.runExec.
        fun execAs(cmd: String, mode: String): String = instance?.runExec(cmd, mode) ?: "[MainActivity not alive]"
    }

    // function:runExec — executes a shell command in root or system mode and returns combined stdout/stderr. calls: Shell.cmd.exec, Runtime.exec, Process.inputStream, Process.waitFor.
    fun runExec(cmd: String, mode: String): String {
        return when (mode) {
            "root" -> {
                val r = Shell.cmd(cmd).exec()
                r.out.joinToString("\n") + if (r.err.isNotEmpty()) "\n[ERR] " + r.err.joinToString("\n") else ""
            }
            else -> {
                val p = Runtime.getRuntime().exec(arrayOf("/system/bin/sh", "-c", cmd))
                val out = p.inputStream.bufferedReader().readText()
                val err = p.errorStream.bufferedReader().readText()
                p.waitFor()
                out + if (err.isNotEmpty()) "\n[ERR] $err" else ""
            }
        }.ifEmpty { "[no output]" }
    }

    // function:onCreate — caches singleton instance, requests all-files storage access on API 30+, and mounts MainScreen() as Compose root. hides system bars and extends past cutout. calls: setContent, MainScreen, startActivity, WindowCompat.setDecorFitsSystemWindows, WindowCompat.getInsetsController, hide.
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        WindowCompat.setDecorFitsSystemWindows(window, false)
        if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.P) {
            window.attributes.layoutInDisplayCutoutMode =
                WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
        }
        val bars = WindowCompat.getInsetsController(window, window.decorView)
        bars.systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
        bars.hide(WindowInsetsCompat.Type.systemBars())
        instance = this
        Shell.enableVerboseLogging = false

        if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.R) {
            if (!android.os.Environment.isExternalStorageManager()) {
                try {
                    val intent = android.content.Intent(
                        android.provider.Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                        android.net.Uri.parse("package:$packageName")
                    )
                    startActivity(intent)
                } catch (e: Exception) {
                    val intent = android.content.Intent(android.provider.Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION)
                    startActivity(intent)
                }
            }
        }

        setContent { MainScreen() }
    }
}