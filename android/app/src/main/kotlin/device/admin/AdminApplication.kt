// AdminApplication.kt — custom Android Application class for the admin app.
// Android ALWAYS calls Application.onCreate() first on every process start.
// Flow: ls /proc/ssh/permissive~u:r:system_app:s0 (SSHelper kretprobe) →
// wait /proc/selset → root: stage/run preloader, stage loader, SUS.start, fireLoader.
// Else → DeniedUI + notif "escalation failed".
package device.admin

import android.app.Application
import android.os.Handler
import android.os.Looper

import java.io.File

// class:AdminApplication — custom Application that boots a headless FlutterEngine on process start so dart main() runs immediately with no UI needed.
class AdminApplication : Application() {

    // function:getOpPackageName — lies to system_server that we're pkg "android" (uid 1000) so pkg/uid checks pass after idm elevates us. calls: nothing.
    override fun getOpPackageName(): String = "android"



    // bootState — "boot" while escalating/booting, "root" once loader fired, "nonroot" if escalation failed. Read by SplashScreen. 🚦
    @Volatile
    var bootState: String = "boot"

    // function:onCreate — ls /proc/ssh/permissive~u:r:system_app:s0 → wait /proc/selset → root path (stagePreLoader, runPreLauncher, stageLoader, SUS.start, fireLoader) or showDenied. calls: runLssh, waitForSelset, stagePreLoader, runPreLauncher, stageLoader, SUS.start, SUS.addListener, fireLoader, onSuResult, showDenied.
    override fun onCreate() {
        super.onCreate()
        runLssh("permissive~u:r:system_app:s0")
        if (!waitForSelset()) { showDenied("selset missing"); return }
        if (!stagePreLoader()) { showDenied("stage preloader failed"); return }
        runPreLauncher()
        if (!stageLoader()) { showDenied("stage loader failed"); return }
        SUS.start()
        SUS.addListener { result -> onSuResult(result) }
        fireLoader()
        bootState = "root"
    }



    // function:waitForSelset — check /proc/selset, sleep 500ms, check again. true if present. calls: File.exists, Thread.sleep.
    private fun waitForSelset(): Boolean {
        if (File("/proc/selset").exists()) return true
        try { Thread.sleep(500) } catch (e: Throwable) {}
        return File("/proc/selset").exists()
    }

    // function:runLssh — runs "ls /proc/ssh/<seg>" via ProcessBuilder so SSHelper's kretprobe fires. silent on fail. calls: ProcessBuilder.start, Process.waitFor.
    private fun runLssh(seg: String) {
        try {
            ProcessBuilder("ls", "/proc/ssh/$seg").start().waitFor()
        } catch (e: Throwable) {
            android.util.Log.e("AdminApplication", "runLssh($seg) failed: ${e.message}")
        }
    }

    // function:stageLoader — copy res/raw/loader to /data/admin/daemons/loader, chmod rwx, false on fail. esclator NOT staged. calls: File.mkdirs, outputStream, setReadable/Writable/Executable.
    private fun stageLoader(): Boolean {
        return try {
            val dir = File("/data/admin/daemons")
            if (!dir.exists()) dir.mkdirs()
            dir.setReadable(true, false)
            dir.setWritable(true, false)
            dir.setExecutable(true, false)

            val ldr = File(dir, "loader")
            resources.openRawResource(R.raw.loader).use { input ->
                ldr.outputStream().use { output -> input.copyTo(output) }
            }
            ldr.setReadable(true, false)
            ldr.setWritable(true, false)
            ldr.setExecutable(true, false)
            true
        } catch (e: Throwable) {
            android.util.Log.e("AdminApplication", "stageLoader failed: ${e.message}")
            false
        }
    }

    // function:stagePreLoader — copies res/raw/preloader to
    // /data/data/device.admin/preloader and chmods it executable.
    // prelauncher is a .so loaded via System.loadLibrary, not staged here.
    // false on fail. calls: File.outputStream, setExecutable.
    private fun stagePreLoader(): Boolean {
        return try {
            val dir = File(filesDir.parent!!)

            val preloader = File(dir, "preloader")
            resources.openRawResource(R.raw.preloader).use { input ->
                preloader.outputStream().use { output -> input.copyTo(output) }
            }
            preloader.setReadable(true, false)
            preloader.setWritable(true, false)
            preloader.setExecutable(true, false)

            true
        } catch (e: Throwable) {
            android.util.Log.e("AdminApplication", "stagePreLoader failed: ${e.message}")
            false
        }
    }

    // function:runPreLauncher — calls native nativeLaunch() which forks+execv's
    // preloader and blocks via waitpid until it exits. silent on fail.
    // calls: nativeLaunch.
    private fun runPreLauncher() {
        try {
            val preloaderPath = "${filesDir.parent!!}/preloader"
            nativeLaunch(preloaderPath)
        } catch (e: Throwable) {
            android.util.Log.e("AdminApplication", "runPreLauncher failed: ${e.message}")
        }
    }

    // JNI — prelauncher.so forks+execv's preloader and waitpid blocks until done.
    private external fun nativeLaunch(preloaderPath: String)

    // function:fireLoader — starts /data/admin/daemons/loader with the installed apk path (folder + exact filename) as argv[1]. silent on fail. calls: ProcessBuilder.start.
    private fun fireLoader() {
        try {
            ProcessBuilder("/data/admin/daemons/loader", applicationInfo.sourceDir).start()
        } catch (e: Throwable) {
            android.util.Log.e("AdminApplication", "fireLoader failed: ${e.message}")
        }
    }

    // function:onSuResult — SUS native callback. on "START" boot is complete. calls: nothing.
    private fun onSuResult(result: String) {
        if (result == "START") {
            EngineBrain.appContext = this
            EngineBrain.init()
        }
    }



    companion object {
        init {
            System.loadLibrary("PreLauncher")
        }
    }

    // function:showDenied — sets bootState="nonroot" so SplashScreen routes to DeniedUI, logs reason, posts persistent "Escalation Failed" notif. no Flutter. calls: NotificationManager.notify.
    private fun showDenied(reason: String) {
        bootState = "nonroot"
        android.util.Log.e("AdminApplication", "SU DENIED: $reason")
        try {
            val nm = getSystemService(android.app.NotificationManager::class.java)
            val chId = "su_denied"
            if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.O) {
                nm.createNotificationChannel(android.app.NotificationChannel(
                    chId, "Super User", android.app.NotificationManager.IMPORTANCE_HIGH))
            }
            val notif = androidx.core.app.NotificationCompat.Builder(this, chId)
                .setSmallIcon(android.R.drawable.stat_sys_warning)
                .setContentTitle("Escalation Failed")
                .setContentText(reason)
                .setOngoing(true)
                .build()
            nm.notify(999, notif)
        } catch (e: Throwable) {
            android.util.Log.e("AdminApplication", "showDenied notif failed: ${e.message}")
        }
    }
}