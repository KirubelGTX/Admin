package device.admin

import android.content.Context

// AutoKillNotif.kt — owns the "Remaining time for X" notification. show()
// starts a 1s poll of AutoKillHelperBridge, hide() cancels it + logs why. 🕵️
object AutoKillNotif {
    private const val CHANNEL_ID = "autokill_channel"
    private const val NOTIF_ID = 4242

    // handler/tickRunnable/currentPkg — the live poll loop + which pkg it's for 🐏
    private var handler: android.os.Handler? = null
    private var tickRunnable: Runnable? = null
    private var currentPkg: String? = null

    // function:show — stops any previous poll, starts a fresh 1s poll for pkg. calls: hide, ensureChannel, labelFor, AutoKillHelperBridge.getRemaining, postNotif.
    fun show(ctx: Context, pkg: String) {
        hide(ctx, reason = "restarting_poll")
        currentPkg = pkg
        ensureChannel(ctx)
        val label = labelFor(ctx, pkg)
        val h = android.os.Handler(android.os.Looper.getMainLooper())
        handler = h
        val r = object : Runnable {
            override fun run() {
                if (currentPkg != pkg) return
                val secs = AutoKillHelperBridge.getRemaining(pkg)
                if (secs < 0) { hide(ctx, pkg, "process_gone"); return }
                postNotif(ctx, label, secs)
                h.postDelayed(this, 1000)
            }
        }
        tickRunnable = r
        h.post(r)
    }

    // function:hide — stops the poll + cancels the notif for pkg (or force if null), logs reason. calls: Handler.removeCallbacks, NotificationManagerCompat.cancel, LogStore.push.
    fun hide(ctx: Context, pkg: String? = null, reason: String = "unknown") {
        if (pkg != null && currentPkg != pkg) return
        val dismissedPkg = currentPkg
        handler?.let { h -> tickRunnable?.let { h.removeCallbacks(it) } }
        handler = null
        tickRunnable = null
        currentPkg = null
        try {
            androidx.core.app.NotificationManagerCompat.from(ctx).cancel(NOTIF_ID)
        } catch (_: Throwable) {}
        if (dismissedPkg != null) {
            LogStore.push("AutoKillNotif: dismissed for $dismissedPkg, reason=$reason")
        }
    }

    // function:ensureChannel — creates the notif channel once on API 26+. calls: NotificationManager.createNotificationChannel.
    private fun ensureChannel(ctx: Context) {
        if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.O) {
            val channel = android.app.NotificationChannel(
                CHANNEL_ID, "Auto-Kill Timer", android.app.NotificationManager.IMPORTANCE_LOW
            )
            ctx.getSystemService(android.app.NotificationManager::class.java).createNotificationChannel(channel)
        }
    }

    // function:labelFor — app label for pkg, falls back to pkg name. calls: PackageManager.getApplicationLabel.
    private fun labelFor(ctx: Context, pkg: String): String {
        return try {
            val info = ctx.packageManager.getApplicationInfo(pkg, 0)
            ctx.packageManager.getApplicationLabel(info).toString()
        } catch (_: Throwable) { pkg }
    }

    // function:formatHMS — total seconds -> "xx:xx:xx". calls: nothing.
    private fun formatHMS(totalSecs: Int): String {
        val h = totalSecs / 3600
        val m = (totalSecs % 3600) / 60
        val s = totalSecs % 60
        return String.format("%02d:%02d:%02d", h, m, s)
    }

    // function:postNotif — builds + fires the low-priority notif with the current countdown. calls: formatHMS, NotificationManagerCompat.notify.
    private fun postNotif(ctx: Context, label: String, secs: Int) {
        val notification = androidx.core.app.NotificationCompat.Builder(ctx, CHANNEL_ID)
            .setSmallIcon(android.R.drawable.ic_lock_idle_alarm)
            .setContentTitle("Auto-Kill")
            .setContentText("Remaining time for \"$label\" is ${formatHMS(secs)}")
            .setOngoing(true)
            .setOnlyAlertOnce(true)
            .build()
        try {
            androidx.core.app.NotificationManagerCompat.from(ctx).notify(NOTIF_ID, notification)
        } catch (_: Throwable) {}
    }
}