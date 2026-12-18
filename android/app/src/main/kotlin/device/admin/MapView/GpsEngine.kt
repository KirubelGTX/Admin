// GpsEngine.kt — own MapLibre location engine, asks Android's gps chip first and uses network only when gps is silent.
// Used by MapLocation instead of MapLibre's default engine (which picked the slow fused provider).
// The PendingIntent versions are not used by LocationComponent, so they do nothing.
package device.admin.MapView

import android.annotation.SuppressLint
import android.app.PendingIntent
import android.content.Context
import android.location.LocationListener
import android.location.LocationManager
import android.os.Looper
import android.os.SystemClock
import org.maplibre.android.location.engine.LocationEngine
import org.maplibre.android.location.engine.LocationEngineCallback
import org.maplibre.android.location.engine.LocationEngineRequest
import org.maplibre.android.location.engine.LocationEngineResult

// class:GpsEngine — location engine, gps always passes, network passes only if gps was silent for 5 s. calls: LocationManager.
class GpsEngine(context: Context) : LocationEngine {
    private val manager = context.getSystemService(Context.LOCATION_SERVICE) as LocationManager
    private val listeners = HashMap<LocationEngineCallback<LocationEngineResult>, List<LocationListener>>()
    private var lastGpsAt = 0L

    // function:getLastLocation — returns last known gps (or network) location, or a failure. calls: LocationManager.getLastKnownLocation.
    @SuppressLint("MissingPermission")
    override fun getLastLocation(callback: LocationEngineCallback<LocationEngineResult>) {
        val loc = manager.getLastKnownLocation(LocationManager.GPS_PROVIDER)
            ?: manager.getLastKnownLocation(LocationManager.NETWORK_PROVIDER)
        if (loc != null) callback.onSuccess(LocationEngineResult.create(loc)) else callback.onFailure(Exception("no last location"))
    }

    // function:requestLocationUpdates — listens to gps + network and feeds the callback by the 5 s rule. calls: LocationManager.requestLocationUpdates.
    @SuppressLint("MissingPermission")
    override fun requestLocationUpdates(request: LocationEngineRequest, callback: LocationEngineCallback<LocationEngineResult>, looper: Looper?) {
        val gps = LocationListener { loc ->
            lastGpsAt = SystemClock.elapsedRealtime()
            callback.onSuccess(LocationEngineResult.create(loc))
        }
        val net = LocationListener { loc ->
            if (SystemClock.elapsedRealtime() - lastGpsAt > 5000L) callback.onSuccess(LocationEngineResult.create(loc))
        }
        listeners[callback] = listOf(gps, net)
        val where = looper ?: Looper.getMainLooper()
        manager.requestLocationUpdates(LocationManager.GPS_PROVIDER, request.interval, 0f, gps, where)
        manager.requestLocationUpdates(LocationManager.NETWORK_PROVIDER, request.interval, 0f, net, where)
    }

    // function:requestLocationUpdates — PendingIntent version, not used by LocationComponent, does nothing. calls: nothing.
    override fun requestLocationUpdates(request: LocationEngineRequest, pendingIntent: PendingIntent) {}

    // function:removeLocationUpdates — stops the gps + network listeners of this callback. calls: LocationManager.removeUpdates.
    override fun removeLocationUpdates(callback: LocationEngineCallback<LocationEngineResult>) {
        listeners.remove(callback)?.forEach { manager.removeUpdates(it) }
    }

    // function:removeLocationUpdates — PendingIntent version, not used by LocationComponent, does nothing. calls: nothing.
    override fun removeLocationUpdates(pendingIntent: PendingIntent) {}
}