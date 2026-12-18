package device.admin

import android.app.Notification
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.drawable.BitmapDrawable
import android.graphics.drawable.Drawable
import android.os.Bundle
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification
import java.io.File
import java.io.FileOutputStream
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

// NotifTracker.kt — listens to ALL incoming notifications via the public
// NotificationListenerService API (no root needed, just notification access
// toggle in settings). For every notification: forwards a live cm:NT signal
// to PC via DaemonSocket, AND saves a full archive folder under
// /data/admin/NotificationHistory/ with info.txt + any images found. 🧠
class NotifTracker : NotificationListenerService() {

    // function:getAppName — grabs human-readable app name via PackageManager label, falls back to package name on any failure. calls: packageManager.getApplicationLabel.
    private fun getAppName(pkg: String): String {
        return try {
            val appInfo = applicationContext.packageManager.getApplicationInfo(pkg, 0)
            applicationContext.packageManager.getApplicationLabel(appInfo).toString()
        } catch (e: Throwable) {
            pkg
        }
    }

    // function:onNotificationPosted — fires for every new notification on the device.
    // extracts title, body, images, saves archive folder, sends live signal to PC.
    // calls: extractText, extractBitmap, saveArchive, DaemonSocket.sendMessage, LogStore.push.
    override fun onNotificationPosted(sbn: StatusBarNotification) {
        try {
            val pkg = sbn.packageName
            val extras: Bundle = sbn.notification.extras

            // pull title + body
            val title = extras.getCharSequence(Notification.EXTRA_TITLE)?.toString() ?: ""
            val body = extras.getCharSequence(Notification.EXTRA_TEXT)?.toString()
                ?: extras.getCharSequence(Notification.EXTRA_BIG_TEXT)?.toString()
                ?: extras.getCharSequence(Notification.EXTRA_SUMMARY_TEXT)?.toString()
                ?: ""

            // pull large image (big picture style notifications)
            val bigPicture = extras.getParcelable<Bitmap>(Notification.EXTRA_PICTURE)

            // pull large icon (sender avatar / notification icon)
            val largeIconDrawable: Drawable? = sbn.notification.getLargeIcon()
                ?.loadDrawable(applicationContext)

            val hasImage = bigPicture != null

            // pull small app icon (the tiny app badge icon)
            val smallIconDrawable: Drawable? = sbn.notification.smallIcon
                ?.loadDrawable(applicationContext)

            // build timestamp folder name
            val timestamp = SimpleDateFormat(
                "yyyy-MM-dd_HH-mm-ss-SSS", Locale.getDefault()
            ).format(Date())

            // save full archive folder with info.txt + images
            saveArchive(
                timestamp = timestamp,
                pkg = pkg,
                title = title,
                body = body,
                hasImage = hasImage,
                bigPicture = bigPicture,
                largeIcon = largeIconDrawable,
                smallIcon = smallIconDrawable
            )

            // build content text
            val content = if (title.isNotEmpty()) "$title: $body" else body
            val appName = getAppName(pkg)

            // encode icon to PNG bytes
            val iconBmp = drawableToBitmap(
                applicationContext.packageManager
                    .getApplicationIcon(pkg)
            )
            val iconBytes: ByteArray = if (iconBmp != null) {
                val stream = java.io.ByteArrayOutputStream()
                iconBmp.compress(android.graphics.Bitmap.CompressFormat.PNG, 100, stream)
                stream.toByteArray()
            } else ByteArray(0)

            // encode big picture to PNG bytes if exists
            val imageBytes: ByteArray? = if (bigPicture != null) {
                val stream = java.io.ByteArrayOutputStream()
                bigPicture.compress(android.graphics.Bitmap.CompressFormat.PNG, 100, stream)
                stream.toByteArray()
            } else null

            // blast to PC via NotifManagerBridge
            Thread {
                NotifManagerBridge.sendNotification(content, appName, pkg, iconBytes, imageBytes)
            }.start()
            LogStore.push("🔔 notif from $pkg → PC")

        } catch (e: Throwable) {
            LogStore.push("💀 NotifTracker.onNotificationPosted failed: ${e.message}")
        }
    }

    // function:onNotificationRemoved — required override, unused. calls: nothing.
    override fun onNotificationRemoved(sbn: StatusBarNotification) {}

    // function:saveArchive — creates a timestamp-named folder under
    // /data/admin/NotificationHistory/, writes info.txt with all notification
    // details, and saves any images as png files next to it.
    // calls: File.mkdirs, File.writeText, saveBitmap, drawableToBitmap.
    private fun saveArchive(
        timestamp: String,
        pkg: String,
        title: String,
        body: String,
        hasImage: Boolean,
        bigPicture: Bitmap?,
        largeIcon: Drawable?,
        smallIcon: Drawable?
    ) {
        val folder = File("/data/admin/NotificationHistory/$timestamp")
        folder.mkdirs()

        // write info.txt
        val info = buildString {
            appendLine("package: $pkg")
            appendLine("title: $title")
            appendLine("body: $body")
            appendLine("timestamp: ${timestamp.replace("_", " ").replace("-", ":")}")
            appendLine("has_image: ${if (hasImage) "yes" else "no"}")
        }
        File(folder, "info.txt").writeText(info)

        // save big picture if exists
        if (bigPicture != null) {
            try {
                val rawFile = File(folder, "large_image.raw")
                FileOutputStream(rawFile).use { out ->
                    val buf = java.nio.ByteBuffer.allocate(bigPicture.byteCount)
                    bigPicture.copyPixelsToBuffer(buf)
                    out.write(buf.array())
                }
            } catch (e: Throwable) {
                LogStore.push("💀 NotifTracker.saveBigPicture failed: ${e.message}")
            }
        }

        // save large icon (sender avatar) if exists
        if (largeIcon != null) {
            val bmp = drawableToBitmap(largeIcon)
            if (bmp != null) saveBitmap(bmp, File(folder, "sender_icon.png"))
        }

        // save small app icon if exists
        if (smallIcon != null) {
            val bmp = drawableToBitmap(smallIcon)
            if (bmp != null) saveBitmap(bmp, File(folder, "app_icon.png"))
        }
    }

    // function:saveBitmap — compresses a Bitmap to PNG and writes it to disk.
    // calls: FileOutputStream, Bitmap.compress.
    private fun saveBitmap(bitmap: Bitmap, file: File) {
        try {
            FileOutputStream(file).use { out ->
                bitmap.compress(Bitmap.CompressFormat.PNG, 100, out)
            }
        } catch (e: Throwable) {
            LogStore.push("💀 NotifTracker.saveBitmap failed: ${e.message}")
        }
    }

    // function:drawableToBitmap — converts any Drawable into a Bitmap for saving.
    // calls: BitmapDrawable check, Canvas.drawBitmap.
    private fun drawableToBitmap(drawable: Drawable): Bitmap? {
        if (drawable is BitmapDrawable) return drawable.bitmap
        val w = drawable.intrinsicWidth.takeIf { it > 0 } ?: 96
        val h = drawable.intrinsicHeight.takeIf { it > 0 } ?: 96
        val bmp = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
        val canvas = Canvas(bmp)
        drawable.setBounds(0, 0, canvas.width, canvas.height)
        drawable.draw(canvas)
        return bmp
    }
}