// FormatDuration.kt — turns total seconds into an "Xh Ym Zs" text.
// Used by AppActionsSheet.kt and AutoKillDialog.kt.

package device.admin.ui

// function:formatDuration — converts total seconds to "Xh Ym Zs" string. calls: nothing.
fun formatDuration(totalSeconds: Int): String {
    val h = totalSeconds / 3600
    val m = (totalSeconds % 3600) / 60
    val s = totalSeconds % 60
    return "${h}h ${m}m ${s}s"
}