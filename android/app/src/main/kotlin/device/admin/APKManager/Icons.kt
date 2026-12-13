package device.admin

import android.content.Context
import android.graphics.Bitmap
import android.graphics.drawable.BitmapDrawable
import android.util.Base64
import java.io.ByteArrayOutputStream

// Icons.kt — app icon caches (base64 PNG + raw 96x96 RGBA).
// Owns both caches, getIconBase64 and decodeIconToRaw.
// Scanner.kt and Focus.kt read icons from here.
object Icons {
    // iconCache — packageName -> base64 PNG, encoded once per app process 🐏
    private val iconCache = mutableMapOf<String, String>()

    // rawIconCache — packageName -> 96x96 RGBA bytes for focus blast 🖼️
    internal val rawIconCache = mutableMapOf<String, ByteArray>()

    // function:getIconBase64 — returns cached base64 PNG icon, encodes once on first request. calls: PackageManager.getApplicationIcon, Bitmap.compress.
    internal fun getIconBase64(ctx: Context, packageName: String): String? {
        iconCache[packageName]?.let { return it }
        return try {
            val drawable = ctx.packageManager.getApplicationIcon(packageName)
            val bitmap = if (drawable is BitmapDrawable) {
                drawable.bitmap
            } else {
                val bmp = Bitmap.createBitmap(
                    drawable.intrinsicWidth.coerceAtLeast(1),
                    drawable.intrinsicHeight.coerceAtLeast(1),
                    Bitmap.Config.ARGB_8888
                )
                val canvas = android.graphics.Canvas(bmp)
                drawable.setBounds(0, 0, canvas.width, canvas.height)
                drawable.draw(canvas)
                bmp
            }
            val stream = ByteArrayOutputStream()
            bitmap.compress(Bitmap.CompressFormat.PNG, 100, stream)
            val encoded = Base64.encodeToString(stream.toByteArray(), Base64.NO_WRAP)
            iconCache[packageName] = encoded
            encoded
        } catch (e: Throwable) {
            null
        }
    }

    // function:decodeIconToRaw — base64 PNG from iconCache to 96x96 RGBA bytes. calls: Base64.decode, BitmapFactory.decodeByteArray, Bitmap.createScaledBitmap.
    internal fun decodeIconToRaw(pkg: String): ByteArray {
        val b64 = iconCache[pkg] ?: return ByteArray(0)
        return try {
            val png = Base64.decode(b64, Base64.NO_WRAP)
            val bmp = android.graphics.BitmapFactory.decodeByteArray(png, 0, png.size) ?: return ByteArray(0)
            val scaled = android.graphics.Bitmap.createScaledBitmap(bmp, 96, 96, true)
            val buf = java.nio.ByteBuffer.allocate(96 * 96 * 4)
            scaled.copyPixelsToBuffer(buf)
            buf.array()
        } catch (_: Throwable) { ByteArray(0) }
    }
}