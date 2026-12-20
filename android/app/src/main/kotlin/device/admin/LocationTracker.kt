// LocationTracker.kt — watches GPS + compass, fires notif + 3s vibration when you touch any line of a saved reminder while facing that line's picked half.
// Touch = within 5 meters. Cooldown 10s per reminder. Started once by EngineBrain.
// Uses LocationRem, LineTouch, Compass.
package device.admin

import android.app.NotificationChannel
import android.app.NotificationManager
import android.content.Context
import android.location.Location
import android.location.LocationListener
import android.location.LocationManager
import android.media.AudioAttributes
import android.os.Looper
import android.os.SystemClock
import android.os.VibrationEffect
import android.os.Vibrator
import android.view.View
import android.widget.RemoteViews
import androidx.core.app.NotificationCompat

// object:LocationTracker — singleton GPS watcher for location reminders.
object LocationTracker {

    private const val CHANNEL = "admin_location_reminders"
    private const val COOLDOWN_MS = 10_000L
    private const val TOUCH_METERS = 5.0
    private lateinit var ctx: Context
    @Volatile private var rems: List<LocationRemEntry> = emptyList()
    private val lastFire = HashMap<String, Long>()
    private var started = false

    // function:init — starts compass + GPS updates once and loads saved reminders. calls: createChannel, reload, Compass.start, LocationManager.requestLocationUpdates.
    fun init(context: Context) {
        if (started) return
        started = true
        ctx = context.applicationContext
        createChannel()
        reload()
        Compass.start(ctx)
        val lm = ctx.getSystemService(Context.LOCATION_SERVICE) as LocationManager
        try {
            lm.requestLocationUpdates(LocationManager.GPS_PROVIDER, 1000L, 0f, LocationListener { onFix(it) }, Looper.getMainLooper())
        } catch (_: SecurityException) {}
    }

    // function:reload — re-reads the saved reminders from disk. calls: LocationRem.getAll.
    fun reload() { rems = LocationRem.getAll() }

    // function:onFix — for each reminder: any line touching + facing its picked half + cooldown over = fire. calls: LineTouch.touching, LineTouch.facingSide, fire.
    private fun onFix(loc: Location) {
        val az = Compass.azimuth ?: return
        val now = SystemClock.elapsedRealtime()
        for (r in rems) {
            val last = lastFire[r.name]
            if (last != null && now - last < COOLDOWN_MS) continue
            if (r.lines.any { LineTouch.touching(it, loc.latitude, loc.longitude, TOUCH_METERS) && LineTouch.facingSide(it, az) == it.side }) {
                lastFire[r.name] = now
                fire(r.name, r.desc)
            }
        }
    }

    // function:fire — posts the notification (name big, description small) and vibrates 3 seconds. calls: RemoteViews, NotificationCompat.Builder, NotificationSoundPlayer.play, Vibrator.vibrate.
    private fun fire(name: String, desc: String) {
        val nm = ctx.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        val rv = RemoteViews(ctx.packageName, R.layout.location_notif)
        rv.setTextViewText(R.id.locNotifName, name)
        rv.setTextViewText(R.id.locNotifDesc, desc)
        rv.setViewVisibility(R.id.locNotifDesc, if (desc.isBlank()) View.GONE else View.VISIBLE)
        val notif = NotificationCompat.Builder(ctx, CHANNEL)
            .setSmallIcon(android.R.drawable.ic_popup_reminder)
            .setContentTitle(name)
            .setCustomContentView(rv)
            .setStyle(NotificationCompat.DecoratedCustomViewStyle())
            .setAutoCancel(true)
            .setPriority(NotificationCompat.PRIORITY_HIGH)
            .build()
        NotificationSoundPlayer.play(ctx)
        nm.notify(name.hashCode() + (System.currentTimeMillis() % 1_000_000).toInt(), notif)
        val vib = ctx.getSystemService(Context.VIBRATOR_SERVICE) as Vibrator
        val attrs = AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_ALARM).build()
        vib.vibrate(VibrationEffect.createOneShot(3000L, VibrationEffect.DEFAULT_AMPLITUDE), attrs)
    }

    // function:createChannel — creates the notification channel for location reminders. calls: NotificationManager.createNotificationChannel.
    private fun createChannel() {
        val nm = ctx.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        nm.createNotificationChannel(NotificationChannel(CHANNEL, "Location reminders", NotificationManager.IMPORTANCE_HIGH))
    }
}