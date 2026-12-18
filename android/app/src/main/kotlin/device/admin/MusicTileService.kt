// MusicTileService.kt — Quick Settings tile for the admin app.
// Shows a "Music" tile in the quick panel with a play icon.
// When tapped, launches MusicDaemon from /data/admin/daemons/ as root.
// Tile goes active (lit up) when tapped and stays active.
package device.admin

import android.service.quicksettings.TileService
import android.service.quicksettings.Tile
import android.graphics.drawable.Icon


// class:MusicTileService — Quick Settings tile; launches MusicDaemon via root on tap.
class MusicTileService : TileService() {

    // function:onStartListening — sets tile label, icon, and default inactive state when tile becomes visible.
    override fun onStartListening() {
        super.onStartListening()
        qsTile?.apply {
            label = "Music"
            icon = Icon.createWithResource(this@MusicTileService, android.R.drawable.ic_media_play)
            state = Tile.STATE_INACTIVE
            updateTile()
        }
    }

    // function:onClick — launches MusicDaemon from /data/admin/daemons/ as root when tile is tapped. calls: Shell.cmd.exec.
    override fun onClick() {
        super.onClick()
        Thread {
            Shell.cmd("/data/admin/daemons/MusicDaemon &").exec()
        }.start()
        qsTile?.apply {
            state = Tile.STATE_ACTIVE
            updateTile()
        }
    }
}