RestoreReadme
Tool: restore, puts a backup zip back in place and re-applies owner, group, mode and selinux context. Runs on the phone as root.
Usage: restore <zipPath> <context> <uid>

FILES
main.cc          entry point, reads args, runs the steps in order
ZipRead.cc/h     reads the store-only zip, puts every entry back at /<entry name>
ManifestRead.cc/h parses manifest.txt text into lines
NameMap.cc/h     uid number to app name (u0_a228), names back to numbers
ApplyMeta.cc/h   sets owner, group, mode and context from the manifest
build.sh         compiles all .cc with the NDK (aarch64) into build/restore

BUILT
- restores new zips made by backup (full mirrored paths)
- the app gives the context from SeContext, restore keeps its s0:c... part
- gradle task buildRestore copies build/restore to res/raw/restore

OBSERVED PROBLEMS (not handled, not tested)
- old zips with internal/ and external/ folders no longer restore
- zip entry names are trusted, no check for ".." in them
- restore itself does not stop the app (the app does force-stop first)

WORKING PATHS
- PC source: /home/Arch/project/Admin/android/app/src/main/cc/backup/restore/
- phone tool: /data/admin/bin/restore
- context tool: /data/admin/bin/SeContext

LEFT
- nothing decided yet