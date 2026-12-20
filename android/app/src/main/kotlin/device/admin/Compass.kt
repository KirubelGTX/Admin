// Compass.kt — reads accelerometer + magnetometer, keeps latest magnetic-north heading (0..360, 0 = north).
// Light low-pass filter (ALPHA). No map link, pure sensor reader.
// Started by LocationTracker, read by LocationTracker, listeners via addListener.
package device.admin

import android.content.Context
import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import java.util.concurrent.CopyOnWriteArrayList

// object:Compass — singleton heading provider.
object Compass {

    private const val ALPHA = 0.25f

    @Volatile var azimuth: Double? = null

    private val listeners = CopyOnWriteArrayList<(Double) -> Unit>()
    private val acc = FloatArray(3)
    private val mag = FloatArray(3)
    private var haveAcc = false
    private var haveMag = false
    private var started = false

    // function:start — registers accel + mag sensors once, keeps azimuth fresh, tells listeners. calls: SensorManager.registerListener.
    fun start(ctx: Context) {
        if (started) return
        started = true
        val sm = ctx.getSystemService(Context.SENSOR_SERVICE) as SensorManager
        val sa = sm.getDefaultSensor(Sensor.TYPE_ACCELEROMETER) ?: return
        val smg = sm.getDefaultSensor(Sensor.TYPE_MAGNETIC_FIELD) ?: return
        val l = object : SensorEventListener {
            // function:onSensorChanged — turns accel+mag into a heading and tells listeners. calls: SensorManager.getRotationMatrix.
            override fun onSensorChanged(e: SensorEvent) {
                if (e.sensor.type == Sensor.TYPE_ACCELEROMETER) { smooth(acc, e.values, haveAcc); haveAcc = true }
                else { smooth(mag, e.values, haveMag); haveMag = true }
                if (!haveAcc || !haveMag) return
                val r = FloatArray(9)
                if (!SensorManager.getRotationMatrix(r, null, acc, mag)) return
                val east = r[1] - r[2]
                val north = r[4] - r[5]
                val magnetic = Math.toDegrees(Math.atan2(east.toDouble(), north.toDouble()))
                val t = (magnetic % 360.0 + 360.0) % 360.0
                azimuth = t
                listeners.forEach { it(t) }
            }
            // function:onAccuracyChanged — not used. calls: nothing.
            override fun onAccuracyChanged(s: Sensor?, a: Int) {}
        }
        sm.registerListener(l, sa, SensorManager.SENSOR_DELAY_GAME)
        sm.registerListener(l, smg, SensorManager.SENSOR_DELAY_GAME)
    }

    // function:smooth — blends new values into stored, first sample copied. calls: nothing.
    private fun smooth(into: FloatArray, v: FloatArray, have: Boolean) {
        for (i in 0..2) into[i] = if (have) into[i] + ALPHA * (v[i] - into[i]) else v[i]
    }

    // function:addListener — registers a callback fired on every new heading. calls: nothing.
    fun addListener(cb: (Double) -> Unit) { listeners.add(cb) }

    // function:removeListener — unregisters a heading callback. calls: nothing.
    fun removeListener(cb: (Double) -> Unit) { listeners.remove(cb) }
}