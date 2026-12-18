BackupReadme
Tool: backup, zips any number of app data paths into one store-only zip. Runs on the phone as root.
Usage: backup <name> <path1> [path2 ...]

FILES
main.cc          entry point, reads args, runs the 5 steps in order
CheckPaths.cc/h  checks every path exists, stops at the first missing one
ScanInfo.cc/h    counts files, folders and size per path plus total
CopyTree.cc/h    copies each path to /data/admin/tmp/<name>/<full path>
Manifest.cc/h    writes manifest.txt (path perms owner:group context)
ZipStore.cc/h    zips tmp/<name> into /data/admin/backup/<name>.zip, no compression
build.sh         compiles all .cc with the NDK (aarch64) into build/backup

BUILT
- many paths, each mirrored by its full path inside the zip
- output is line buffered, so the app shows it live
- gradle task buildBackup copies build/backup to res/raw/backup

OBSERVED PROBLEMS (not handled, not tested)
- zip has no zip64: max 65535 entries and 4 GB
- tmp/<name> leftovers after zipping were not checked

WORKING PATHS
- PC source: /home/Arch/project/Admin/android/app/src/main/cc/backup/backup/
- phone tool: /data/admin/bin/backup
- tmp folder: /data/admin/tmp/<name>
- zips: /data/admin/backup/<name>.zip

LEFT
- nothing decided yet