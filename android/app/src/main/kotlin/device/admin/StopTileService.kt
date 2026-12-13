// StopTileService.kt — Quick Settings tile that stops any running UIMD lib.
// On tap: connects to /data/admin/UIMD/command via LocalSocket and sends "stop".
// Fire-and-forget action, tile stays inactive. 🛑
package device.admin

import android.net.LocalSocket
import android.net.LocalSocketAddress
import android.service.quicksettings.Tile
import android.service.quicksettings.TileService
import android.graphics.drawable.Icon
import android.util.Log

// class:StopTileService — Quick Settings tile; sends "stop" to UIMD command socket on tap.
class StopTileService : TileService() {

    private val TAG = "StopTileService"

    // function:onStartListening — sets tile label, icon, and inactive state when tile becomes visible.
    override fun onStartListening() {
        super.onStartListening()
        qsTile?.apply {
            label = "Stop"
            icon = Icon.createWithResource(this@StopTileService, android.R.drawable.ic_media_pause)
            state = Tile.STATE_INACTIVE
            updateTile()
        }
    }

    // function:onClick — opens a LocalSocket to UIMD command socket, sends "stop\n", closes. calls: LocalSocket.connect, outputStream.write, close.
    override fun onClick() {
        super.onClick()
        Thread {
            try {
                val sock = LocalSocket()
                sock.connect(LocalSocketAddress("/data/admin/UIMD/command", LocalSocketAddress.Namespace.FILESYSTEM))
                sock.outputStream.write("stop\n".toByteArray())
                sock.outputStream.flush()
                sock.close()
                Log.d(TAG, "stop sent to UIMD ✅")
            } catch (e: Throwable) {
                Log.e(TAG, "stop failed: ${e.message}")
            }
        }.start()
    }
}