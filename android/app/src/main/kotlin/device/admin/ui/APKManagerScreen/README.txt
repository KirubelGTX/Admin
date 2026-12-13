APKManagerScreenReadme
Folder: UI of the Apps manager. Pure logic lives in ../../APKManager/.

FILES
APKManagerScreen.kt     root screen: top bar, Normal/System tabs, app list
AppList.kt              lazy list of app rows
AppTile.kt              one app row with icon, name and status badges
AppIcon.kt              shows a base64 PNG icon, android icon as fallback
AppActionsSheet.kt      long-press sheet: paths, lists, lock, volume, auto-kill, protection, backup, restore
SheetItem.kt            one tappable row inside a sheet
SignalSheet.kt          sends a signal to a process
VolumeDialog.kt         sets or removes an app's volume preset
AutoKillDialog.kt       sets or removes an app's auto-kill timer
DependenciesSheet.kt    lists and removes dependencies of an app
AddDependencySheet.kt   picker to add dependencies
ImprisonedScreen.kt     full screen list of imprisoned apps
FormatDuration.kt       seconds to "Xh Ym Zs" text
BackupDialog.kt         spinner + live output of the backup daemon
ZipPickerDialog.kt      folder browser to pick a backup zip
RestoreConfirmDialog.kt asks to confirm before restoring
RestoreDialog.kt        spinner + live output of the restore daemon

BUILT
- all of the above, backup and restore tested working

OBSERVED PROBLEMS (not handled, not tested)
- Restore data shows even for apps with no data folders
- one pending reply slot in FileManagerBridge, the zip picker and the PC file manager can steal each other's reply

WORKING PATHS
- backend: android/app/src/main/kotlin/device/admin/APKManager/ (Backup.kt, Restore.kt, ZipList.kt)

LEFT
- nothing decided yet