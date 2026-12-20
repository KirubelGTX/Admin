// LineTouch.kt — pure math for one drawn line: which half a point is in, touching the line, which half am I facing.
// Side +1 = left of a→b, -1 = right. Works in meters near the line.
// Called by LocationTracker and LineDrawScreen.
package device.admin

// data class:GeoLine — one saved line (two lat/lon points + picked side ±1).
data class GeoLine(val aLat: Double, val aLon: Double, val bLat: Double, val bLon: Double, val side: Int)

// object:LineTouch — line + side math.
object LineTouch {

    private const val M_LAT = 110540.0
    private const val M_LON = 111320.0

    // function:sideOf — which half (+1 or -1) of line a→b the point p is in. calls: nothing.
    fun sideOf(aLat: Double, aLon: Double, bLat: Double, bLon: Double, pLat: Double, pLon: Double): Int {
        val v = (bLon - aLon) * (pLat - aLat) - (bLat - aLat) * (pLon - aLon)
        return if (v > 0) 1 else -1
    }

    // function:touching — true when point is within radiusM meters of the segment. calls: nothing.
    fun touching(l: GeoLine, pLat: Double, pLon: Double, radiusM: Double): Boolean {
        val c = Math.cos(Math.toRadians(l.aLat))
        val bx = (l.bLon - l.aLon) * M_LON * c
        val by = (l.bLat - l.aLat) * M_LAT
        val px = (pLon - l.aLon) * M_LON * c
        val py = (pLat - l.aLat) * M_LAT
        val len2 = bx * bx + by * by
        val t = if (len2 == 0.0) 0.0 else ((px * bx + py * by) / len2).coerceIn(0.0, 1.0)
        val dx = px - t * bx
        val dy = py - t * by
        return dx * dx + dy * dy <= radiusM * radiusM
    }

    // function:facingSide — which full 180° half (+1 or -1) the compass heading points into. calls: nothing.
    fun facingSide(l: GeoLine, azimuthDeg: Double): Int {
        val c = Math.cos(Math.toRadians(l.aLat))
        val bx = (l.bLon - l.aLon) * M_LON * c
        val by = (l.bLat - l.aLat) * M_LAT
        val fx = Math.sin(Math.toRadians(azimuthDeg))
        val fy = Math.cos(Math.toRadians(azimuthDeg))
        return if (bx * fy - by * fx > 0) 1 else -1
    }
}