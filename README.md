# Admin

### A Root-Level Android System Management & Engineering Platform

**Admin** is an Android system-level management platform built around native execution, kernel-assisted process injection, ART method hooking, and direct interaction with Android's internal services.

It combines a native C/C++ backend with a Jetpack Compose interface to provide system management, process control, automation, inter-process communication, and low-level Android customization.

The project explores how far Android system functionality can be extended without depending on established hooking frameworks such as Xposed, LSPosed, or LSPlant.

---

## Core Architecture

Admin is built around three major layers:

| Layer | Technology | Responsibility |
|---|---|---|
| Interface | Kotlin, Jetpack Compose | User interaction and system management |
| Native backend | C, C++, JNI | Native utilities, daemons, IPC and system operations |
| System integration | Linux kernel, Android ART, SELinux | Process injection, runtime hooking and system-level integration |

### AdminHook

One of the central engineering components is **AdminHook**, a kernel-module-based injection and ART hooking mechanism.

Its architecture consists of:

1. **AdminHook.ko** – Kernel module responsible for process injection through `/proc/ah`.
2. **Native payloads (.so)** – JNI-based libraries loaded into target processes.
3. **ART integration** – Java methods are intercepted by modifying their `ArtMethod` entry points.

The implementation avoids conventional Android hooking frameworks.

Verified capabilities documented in the project include:

- Native library injection into `zygote64` and `app_process`.
- Accessing `JNIEnv` from injected libraries.
- Resolving Java classes through thread context classloaders.
- Instance and static method hooking.
- Support for primitive and object return types.
- Hooking methods in Java boot classes.
- Precise method interception without modifying unrelated methods.

The documented test results include 15/15 user-defined method tests and 3/3 boot ART method tests, with zero crashes.

---

## Features

### System Management

- Root and system command execution.
- Interactive terminal with command history.
- Process management.
- Daemon management.
- System activity monitoring.
- Permission inspection and management.
- Soft reboot controls.
- Enforcement controls.

### Native Infrastructure

- Native C/C++ execution.
- JNI integration with Android runtime.
- Kernel-assisted process injection.
- ART method interception.
- Unix domain socket communication.
- Multithreaded native services.
- Native logging and diagnostics.

### Clipboard Synchronization

A native clipboard integration based on hooking Android's `ClipboardService`.

Capabilities include:

- Monitoring clipboard updates.
- Extracting copied text from `ClipData`.
- Broadcasting clipboard contents to connected clients.
- Receiving text from socket clients and injecting it into Android's clipboard.
- Supporting multiple simultaneous clients.

Communication uses a Unix domain socket:

`/data/admin/clipboard/syssoc`

### Focus Tracking

A native focus-tracking subsystem that monitors the foreground application.

Its architecture combines:

- A Java broadcast receiver.
- A native focus daemon.
- Unix domain socket communication.
- Multiple connected clients.
- Package-name deduplication.
- Automatic daemon restart and stale-focus detection.

**Implementation details (FBR / FocusBroadcastReceiver):**

- `FocusBroadcastReceiver.java` registers a `TaskStackListener` (compiled against the fake stubs in `hidden-stubs/`) with `ActivityTaskManager`, and runs as root under `app_process`, RAM-only (no APK install needed for this piece):
  `CLASSPATH=/data/admin/FBR.dex app_process /data/admin FocusBroadcastReceiver <arg1>`
- On load, `Socket.cc` (built as `FocusSocket.so`) renames the process to `arg1` (rewriting `/proc/self/cmdline` directly, not just the `prctl` comm name) and opens a Unix socket at `/data/admin/Focus/<arg1>`. `Java_FocusBroadcastReceiver_sendPkg()` broadcasts the focused package name to every connected client and drops dead ones.
- `main.cc` (built as `build/Focus`) is the supervisor: it launches up to 4 FBR daemon instances (FBR1–FBR4), connects to each instance's `Focus/<n>` socket, dedupes package names before forwarding to `/data/admin/Focus/command` clients, and runs a health check — if a daemon's reported focus hasn't moved within 5s of a new focus event, that daemon is `killall -9`'d and relaunched automatically (same recovery path on socket disconnect). FBR1 failing is treated as fatal; FBR2–4 retry forever every 30s.
- `build.sh` compiles the stubs, then `FocusBroadcastReceiver.java` (`javac --release 11`, android-34 jar, `d8` from build-tools 34.0.0), and compiles `Socket.cc` / `main.cc` with NDK 28.2.13676358's `aarch64-linux-android29-clang++ -static-libstdc++` (needed to avoid a missing `libc++_shared.so` crash). Outputs land in `build/` (`FBR.dex`, `FocusSocket.so`, `Focus`).
- `Focus.kt` also runs its own `startBackupPoller()` daemon thread, launched from `APKManager.init()`: every 5s it runs `dumpsys window | grep mCurrentFocus | sed -E 's#.*u[0-9]+ ([^/]+)/.*#\1#'`, which already strips everything down to the pkg name. Kotlin then rejects empty output or anything still containing `}` (the sed no-match case, e.g. `NotificationShade` on lockscreen with no `/`). Feeds into the same `onFocusChanged()` as FBR, guarded by a `focusLock` mutex so the two sources never race. Covers the ~20% of cases FBR's binder listener misses.

### Backup & Restore

Native backup and restoration utilities designed to preserve Android filesystem metadata.

**Backup:**
- Validates requested paths.
- Scans filesystem information.
- Copies directory trees.
- Generates metadata manifests.
- Creates ZIP archives.

**Restore:**
- Extracts archived files.
- Restores ownership and group information.
- Restores file permissions.
- Reapplies SELinux contexts.

The restoration process is designed to work with the metadata generated by the backup utility.

**Implementation details:**

- Source lives in `cc/backup/backup/` and `cc/backup/restore/`.
- **Backup** (`main.cc`) takes a backup name plus any number of paths to back up, and runs `CheckPaths → ScanInfo → CopyTree → Manifest → ZipStore`. Gradle task `buildBackup` packages the built binary into `res/raw/backup`; installed on-device at `/data/admin/bin/backup`.
- **Restore** (`main.cc`) takes a `zipPath`, a SELinux context, and a uid, and runs `ZipManifestText → ManifestRead → ZipExtract → ApplyMeta`. Gradle task `buildRestore` packages it into `res/raw/restore`; installed at `/data/admin/bin/restore`. A companion `SeContext` tool (installed at `/data/admin/bin/SeContext`) resolves the SELinux context to pass in.
- The Apps manager screen's long-press popup exposes **Backup data** / **Restore data** actions, with live streamed command output and a spinner. Restore picks its zip through the admin file manager, force-stops the target app first, and shows a confirmation step before running. Tested working end-to-end.

### Auto-Kill (native helper, no pid lookup)

`AutoKillHelper.so` (built from `AutoKillHelper.cc`, replaces the old one-shot `autokilld` daemon) is a single JNI shared lib with one ticker thread managing every app's countdown at once:

- A mutex-guarded `pkg -> {secondsLeft, totalSeconds, paused}` map; the ticker thread decrements every unpaused entry once a second.
- `AutoKillHelperBridge.kt` exposes `start/pause/resume/cancel/getRemaining` per package, and `onKilled(pkg)` is called back from native right after a kill.
- `nativeStart` creates the counter unconditionally — no hold-list check, no pid lookup, no 5s-elapsed liveness check.
- At 0, native calls `AutoKillHelperBridge.killPkg(pkg)`, which runs `am force-stop <pkg>` then `killall -9 <pkg>` (no pid lookup — uid 1000 can't see other apps' `/proc` entries anyway), then native calls `onKilled(pkg)`.
- `AutoKill.kt` tracks which packages have a live counter (`activeCounters`) so `Focus.kt` can resume on refocus instead of restarting from the top.
- `AutoKillNotif.kt` polls `getRemaining()` once a second while the app is focused and shows a notification — `Remaining time for "<app>" is xx:xx:xx` — erased on blur/pause/kill/removal, each dismissal logged to LogStore with its reason (`paused_on_blur`, `process_gone`, `killed`, `removed`).

The old `App Hold` exemption (`hold.list`, pid-based) has been removed from this feature entirely.

### USB Bulk Transport (NetCon / Connector.ko)

An in-progress replacement for the existing pcap/`0x9999` hotspot-based transport between the phone and a PC, using a raw USB bulk connection instead (same protocol payload, different wire):

- `Connector.ko` (source: `cc/USBC/Connector.c`) is a standalone USB composite gadget (`VID:PID 1d6b:0104`) exposing `/proc/connector_in` (PC→phone, blocking read) and `/proc/connector_out` (phone→PC, write). Detach with `echo __detach__ > /proc/connector_out` then `rmmod`.
- **Status:** text transfer works both directions; throughput is still below target — roughly 1.53 MB/s phone→PC measured against a ~10 MB/s target (the old hotspot/RNDIS transport reached 5–10 MB/s). OUT-direction tuning comes after IN hits target.
- Test tools live outside the main tree, in `project/test/` (`pc_recv`, `pc_send`, `phone_send`, `phone_recv`, `phonet`, `usbreceiver`).

### Location Reminders

Reminders that fire by place instead of time. On the Topics page, Rem mode, the **+** button asks Time or Location.

- Location: a full-screen map opens, the user taps pairs of points (2, 4, 6, 8...) to draw many lines under one name, both halves of each line get shaded, and the user taps the half they want for each line. Save works only when the dot count is even and every line has a side. After Save, a dialog asks for the name and an optional description.
- `LocationTracker` (started by `EngineBrain`) watches GPS (every 1 s) and the compass.
- Fires a notification + 3 s vibration when the phone is within 5 m of any of the reminder's lines AND the compass faces that line's picked half (full 180°).
- The notification uses a custom layout (`res/layout/location_notif.xml`): name big and bold, description small and light, description hidden when empty.
- Cooldown 10 s per reminder. It fires every time, it is never marked done.
- Saved at `/data/admin/Configurations/Main/locationRems.txt`, one line per reminder: `name|aLat,aLon,bLat,bLon,side;aLat,aLon,bLat,bLon,side;...|description` (lines split by `;`, description optional, old saves without it still load). Long-press a card in the REM list to erase.
- Map page runs on MapLibre Compose 0.22.0. `CompassHeading` feeds the blue dot. Compass heading = `r[1]-r[2]` east, `r[4]-r[5]` north (top edge + back side summed, no weights). WMM declination correction was tried and removed.
- Regex: no regex in this feature (file parse uses plain split).

### SELinux Context Utilities

Admin includes a native SELinux context calculation utility that examines package information, APK manifests, signing certificates, and applicable rules.

An additional experimental hook, `ConPass`, can apply configured SELinux contexts during application process initialization.

### Additional Dashboard Modules

The application dashboard includes:

- Activity
- Terminal
- File Transfer
- Apps
- Process
- Daemons
- SOC
- Permissions
- Connections
- Volume
- Topics
- Screenshot
- Bandwidth Lock
- Soft Reboot
- Enforcement

---

## Technology Stack

**Android**
- Kotlin
- Jetpack Compose
- Android SDK
- Android ART
- JNI
- AIDL

**Native Development**
- C
- C++
- POSIX threads
- Unix domain sockets
- Linux system interfaces
- ELF and dynamic linking

**System Integration**
- Linux kernel modules
- SELinux
- Android system services
- ART runtime internals
- `/proc` interfaces
- `mprotect`

**Build System**
- Gradle
- Android Gradle Plugin
- Kotlin Gradle Plugin
- Android NDK
- CMake
- Clang

---

## Project Structure

The main Android project lives inside `android/`.

```text
Admin/
│
├── Additionals/
│   └── Hooks/
│       ├── ConPass.c
│       ├── SSHook.c
│       ├── cliphook.c
│       └── install.c
│
├── android/
│   ├── app/
│   │   └── src/main/
│   │       ├── kotlin/
│   │       │   └── device/admin/
│   │       │       ├── ui/
│   │       │       ├── MainActivity.kt
│   │       │       └── ...
│   │       │
│   │       ├── cc/
│   │       │   ├── hooker/
│   │       │   ├── backup/
│   │       │   ├── restore/
│   │       │   ├── FocusTracker/
│   │       │   ├── NetCon/
│   │       │   └── secontext/
│   │       │
│   │       ├── aidl/
│   │       ├── res/
│   │       └── AndroidManifest.xml
│   │
│   ├── build.gradle.kts
│   └── settings.gradle.kts
│
└── hidden-stubs/
```

*This is a simplified overview, not an exhaustive listing — see **Full File Listing** below for every file in the project.*

---

## Build Requirements

The Android project uses the following configured build environment:

| Component | Configuration |
|---|---|
| Android Gradle Plugin | 9.0.1 |
| Kotlin | 2.3.20 |
| Compile SDK | 35 |
| Target SDK | 35 |
| Minimum SDK | 29 |
| Android NDK | 26.1.10909125 |
| Native ABI | arm64-v8a |
| Java compatibility | 17 |

Additional native build utilities may require:

- Linux development environment.
- Android NDK toolchains.
- CMake.
- Clang.
- OpenSSL and Java key-management tools.

Some native build scripts currently contain machine-specific paths. These may need adjustment before building on another development machine.

### Building

From the Android project directory:

```bash
cd android
./gradlew assembleDebug
```

The build also includes custom Gradle tasks that compile several native utilities and package their generated artifacts.

**Note:** A successful build depends on satisfying the individual native build scripts' toolchain and path requirements.

---

## Runtime Requirements

Admin is designed for environments where privileged Android system access is available.

Depending on the feature being used, requirements include:

- Android 10 or newer.
- ARM64 Android environment.
- Root access.
- Compatible kernel and kernel-module support for AdminHook.
- Appropriate SELinux permissions and system access.
- Compatible Android ART and framework internals.

Some features require system-level integration and cannot operate on an ordinary non-rooted Android installation.

---

## Development Status

Admin is an actively developed systems engineering project.

Its components have different levels of maturity. Some mechanisms have documented successful device tests, while other integrations remain device-dependent or experimental.

In particular, ART hooking depends on Android runtime internals, and kernel injection requires compatibility with the target kernel and Android environment.

The project should not be considered universally compatible across Android devices.

### Known Issues & Work in Progress

**Working / tested:**
- FocusBroadcastReceiver (FBR) pipeline — daemon + socket + supervisor, including auto-recovery on stall or disconnect.
- Backup & Restore daemons — wired into the Apps manager UI, tested end-to-end.
- HOLD CURRENT — disk-persisted, confirmed not to interfere with autokill scheduling.

**In progress / known problems:**
- USB bulk transport (`Connector.ko`) — functional but throughput-limited (~1.53 MB/s vs. a ~10 MB/s target); OUT-direction optimization hasn't started yet.
- FBR supervisor (`main.cc`) — `build.sh` is missing its compile line for `main.cc → build/Focus` as of the last update.
- Per-module `README.txt` files (file list + status, one per native module) are being written incrementally — see `cc/backup/backup/README.txt`, `cc/backup/restore/README.txt`, `cc/secontext/README.txt`, and `kotlin/.../APKManagerScreen/README.txt` for the ones that exist so far.
- Connections page port — now read with `getprop service.adb.tls.port` (the old `IAdbManager` reflection read returned 0, so the page showed and sent `ip:0`). A failed read logs `getPort FAILED` under tag `ConnectionsManager`. Not yet confirmed on the device.
- Location reminders — map blue-dot heading lags ~3 s behind the phone (lib's `updateCamera` ease animation restarts every 20 ms). Unfixed. `CompassDbg` log lines still in `Compass.kt`. Standing still on the line while facing the half re-fires every 10 s. GPS provider only (no network fallback), so indoors it may stay silent. Missing location permission is swallowed silently (SecurityException ignored).

**Not yet started / tracked separately:**
- Custom kernel work for the Tecno Spark 10 Pro (KI7, MT6768) target device sits outside this repo and is tracked on its own.

---

## Philosophy

Admin is built around a simple engineering idea:

**Android should be a platform that can be understood, extended, and controlled at every layer of its software stack.**

Rather than treating Android as a collection of isolated applications, Admin explores the interaction between applications, system services, the runtime, native processes, and the Linux kernel.

The goal is to build a flexible system-management platform while developing a deeper understanding of Android internals.

---

## Disclaimer

Admin provides powerful system-level functionality.

Certain modules can modify Android runtime behavior, SELinux contexts, application security checks, and filesystem metadata.

Use these capabilities only on devices you own or are explicitly authorized to modify.

Experimental components may cause instability, application crashes, or system boot problems. Maintain appropriate backups before using system-modifying features.

---

## License

No license information has been established in this project documentation. Refer to the repository's license file or contact the project maintainer before redistributing or reusing its source code.


---

---

## Appendix: Full File Listing

Every file in the project tree (83 folders, 598 files), one line each, grouped by folder — generated from the source directory dump. Entries without a useful leading file-comment are labeled by file type instead of guessed at.

<details>
<summary><strong>Click to expand full file listing</strong></summary>

#### `Additionals/Hooks/`

- **ConPass.c** — ConPass.c — AdminHook payload for zygote64 (Android 13 / aarch64). Hooks libandroid_runtime.so's GOT slot for selinux_android_setcontext...
- **ConPass.so** — Compiled native shared library (binary)
- **SSHook.c** — SSHook.c — AdminHook payload: force-allow screenshots from all apps...
- **bc.sh** — Shell script
- **bco.sh** — Shell script
- **bi.sh** — Shell script
- **bs.sh** — Shell script
- **cliphook.c** — cliphook.c — AdminHook payload for clipboard sync on Android 13...
- **cliphook.so** — Compiled native shared library (binary)
- **install.c** — install.c — AdminHook payload for system_server injection. Hooks PackageManagerServiceUtils.verifySignatures() via ArtMethod entry_point...
- **install.so** — Compiled native shared library (binary)
- **pc.sh** — Shell script
- **pco.sh** — Shell script
- **pi.sh** — Shell script
- **ps.sh** — Shell script
- **sshook.so** — Compiled native shared library (binary)

#### `Additionals/decompiler/`

- **CMakeLists.txt** — CMakeLists.txt Builds "boot" binary — boot.img unpacker/packer Links: zlib, lz4, lzma, bz2 Sources: all .cc under src
- **build.sh** — Shell script

#### `Additionals/decompiler/src/`

- **BootImage.cc** — BootImage.cc Implements BootHeader parse/write and sha1-based id computation. v0-v2: classic layout with page_size...
- **BootImage.h** — BootImage.h AOSP boot.img header parser and writer for versions 0-4. Stores raw header bytes so unknown fields are preserved on repack...
- **BootMain.cc** — BootMain.cc Entry point for "boot" binary. Routes argv to unpack or pack...
- **BootPack.cc** — BootPack.cc Implements "boot pack <folder>" — rebuilds boot.img from unpacked files...
- **BootUnpack.cc** — BootUnpack.cc Implements "boot unpack <img>" — splits boot.img and dumps pieces...
- **Compress.cc** — Compress.cc Implements compression detect + compress + decompress for boot.img. Legacy lz4 = 4-byte magic + repeated (size, block)...
- **Compress.h** — Compress.h Detect and (de)compress boot.img sections: gzip, lz4, lz4 legacy, xz, lzma, bzip2. Ramdisk and kernel are often compressed...
- **Cpio.cc** — Cpio.cc Implements newc cpio parse, serialize, extract, and build-from-dir. Uses only <filesystem>, <fstream>, <cstring>, <algorithm>...
- **Cpio.h** — Cpio.h Reads and writes Linux "newc" cpio archives (magic 070701). Ramdisk in boot.img is a cpio archive, possibly compressed...
- **HeaderTxt.cc** — HeaderTxt.cc Implements HeaderTxt write/read as flat key=value text. Format is line-based, one key per line, unknown keys ignored on read...
- **HeaderTxt.h** — HeaderTxt.h Stores human-readable boot.img header info in a flat key=value text file...
- **NameUtil.cc** — NameUtil.cc Implements nextFreeName used to avoid overwriting existing boot images. Appends -1, -2...
- **NameUtil.h** — NameUtil.h Picks a non-conflicting output file name. Used by BootPack when writing the repacked boot image...

#### `Additionals/dumper/`

- **History.txt** — Text notes/README
- **USER.txt** — Text notes/README
- **dumper.py** — (no leading comment found — content not summarized)
- **extractor.py** — Comment extraction — same solid logic from original, untouched
- **main.py** — main.py: the only file you run. Flags: --mode-dump, --mode-extract, --mode-split (combine with commas), --chunk-N...
- **splitter.py** — (no leading comment found — content not summarized)
- **statreport.py** — statreport.py: builds the quick stat tree for --mode-stat...

#### `Additionals/fakeinit/`

- **FakeInit** — (no leading comment found — content not summarized)
- **FakeInit.cc** — FakeInit.cc — fake /init for Android boot.img ramdisk...
- **Makefile** — (no leading comment found — content not summarized)

#### `Additionals/fakeinit/include/`

- **FontEngine.cc** — FontEngine.cc — TTF → RGBA text rasterizer helper lib...
- **FontEngine.h** — FontEngine.h — public declarations for FontEngine's text drawing API...
- **stb_truetype.h** — stb_truetype.h - v1.26 - public domain authored from 2009-2021 by Sean Barrett / RAD Game Tools...

#### `Additionals/fastboot/`

- **boot.img** — (no leading comment found — content not summarized)
- **bootloader** — (no leading comment found — content not summarized)
- **bootloader.c** — include <stdio.h include <fcntl.h include <unistd.h include <string.h include <termios.h include <time.h
- **fake** — (no leading comment found — content not summarized)

#### `android/`

- **.gitignore** — Git ignore rules
- **admin_android.iml** — (no leading comment found — content not summarized)
- **build.gradle.kts** — Root-level Gradle configuration for the admin Android build...
- **gradle.properties** — Build/config properties file
- **gradlew** — (no leading comment found — content not summarized)
- **gradlew.bat** — (no leading comment found — content not summarized)
- **local.properties** — Build/config properties file
- **settings.gradle.kts** — Configures Maven repositories (Google, Maven Central, JitPack, Gradle Plugin Portal), applies the Android and Kotlin Gradle plugins...

#### `android/app/`

- **CMakeCache.txt** — This is the CMakeCache file. For build in directory: /home/Arch/project/Admin/android/app It was generated by CMake: /usr/bin/cmake You can...
- **CMakeLists.txt** — Builds native C++ shared library for the admin app: 'AvalancheEngine' — XXH3 64-bit file integrity hashing via JNI...
- **build.gradle.kts** — Gradle Kotlin-DSL build config
- **proguard-rules.pro** — ProGuard/R8 rules file

#### `android/app/src/main/`

- **AndroidManifest.xml** — Declares every permission, service, activity, and receiver the admin Android app uses...

#### `android/app/src/main/cc/`

- **Authenticator.cc** — Authenticator.cc — SecureBox userspace auth client (JNI). Ports test3.c logic into a shared lib loaded by AuthBridge.kt...
- **AvalancheEngine.cc** — AvalancheEngine.cc — XXH3 64-bit file integrity engine for admin Android side...
- **CASHMEM.cc** — CASHMEM.cc - Centralized Admin Shared Memory daemon (SMD) Owns named memfd-backed shared memory blocks, hands out real fds via SCM_RIGHTS...
- **ClipManager.cc** — ClipManager.cc — standalone clipboard bridge (no JNI, no Java)...
- **DaemonSocketManager.cc** — DaemonSocketManager.cc — native JNI module owning the REAL unix domain socket connections to LocalBlaster (command + message)...
- **Esclator.cc** — Esclator.cc — one-shot root esclator, fired by EngineBrain.init after AdminApplication already wrote permissive system_app...
- **FileManager.cc** — FileManager.cc — standalone daemon (Android). Creates one unix command socket at /data/admin/FileManager/command...
- **FileManagerSocket.cc** — FileManagerSocket.cc — native JNI module owning the raw unix domain socket connection to FileManager.cc (command only, no message socket)...
- **FocusTrackerSocket.cc** — FocusTrackerSocket.cc — JNI client for /data/admin/Focus/command...
- **GlassSnap.cc** — GlassSnap.cc — UIMD helper lib. Run via `run GlassSnap.so`...
- **IconManager.cc** — IconManager.cc — JNI shared library for sending app icon PNG frames to PC...
- **Launcher.cc** — Launcher.cc — one-shot supervisor for UIMD...
- **Loader.cc** — Loader.cc — one-shot APK resource extractor...
- **ModHelper.cc** — ModHelper.cc — one-shot helper that whitelists its own pid via /proc/selset then loads or unloads any kernel module by path/name via raw...
- **MusicDaemon.cc** — MusicDaemon.cc New flow: 1. create /data/admin/MusicD/command and listen on it 2. connect to TouchServer command socket 3...
- **NotificationManager.cc** — NotificationManager.cc — JNI shared library for sending notifications to PC...
- **PatternScreen.cc** — PatternScreen.cc — UIMD helper lib (record mode)...
- **PreLauncher.cc** — PreLauncher.cc — JNI .so loaded by AdminApplication to fork+exec PreLoader and block until it exits via waitpid...
- **PreLoader.cc** — PreLoader.cc — one-shot uid-0 escalator + /data/admin bootstrapper...
- **ReminderSocket.cc** — ReminderSocket.cc — JNI helper that creates one unix socket, waits for PatternScreen's result line...
- **SU.cc** — SU.cc — JNI lib owning the /data/admin/su unix socket. AdminApplication starts it first, then fires Esclator...
- **Shell.cc** — Shell.cc — JNI lib backing device.admin.Shell (a drop-in for libsu)...
- **SocketManager.cc** — SocketManager.cc — JNI shared library owning the unix domain socket at /data/admin/mainsocket...
- **TouchServer.cc** — TouchServer.cc — transparent input proxy for touch + 3 hardware keys Grabs /dev/input/event4 (touch) and /dev/input/event2...
- **TouchSocket.cc** — TouchSocket.cc — persistent unix-socket client to TouchServer's command socket...
- **UIMD.cc** — include <stdio.h include <stdlib.h include <string.h include <fcntl.h include <unistd.h include <stdint.h include <signal.h include...
- **UIMDStream.cc** — UIMDStream.cc — UIMD helper lib for continuous raw video streaming. On load: if a VD session is already alive, rejects and exits...
- **alarmSocket.cc** — alarmSocket.cc — JNI helper that owns the persistent connection to alarmd's command socket (/data/admin/alarm/command)...
- **alarmd.cc** — alarmd.cc — per-alarm scheduling daemon. Reads /data/admin/alarm/auto, spawns one worker thread per active alarm...
- **almighty.cc** — almighty.cc — root daemon, fired by loader (or already alive from prior boot). Inherits uid 0 + u:r:su:s0 (permissive)...
- **AutoKillHelper.cc** — AutoKillHelper.cc — single-ticker-thread JNI lib: multi-counter auto-kill with pause/resume/cancel/getRemaining...
- **protect.cc** — protect.cc — one-shot Android daemon. Takes a pid as argv[1], makes sure /data/admin/protection exists...
- **xxhash.h** — (no leading comment found — content not summarized)

#### `android/app/src/main/cc/BandLock/`

- **.BandLock.ko.cmd** — (no leading comment found — content not summarized)
- **.BandLock.mod.o.cmd** — (no leading comment found — content not summarized)
- **.BandLock.o.cmd** — (no leading comment found — content not summarized)
- **BandLock.c** — BandLock.c — kernel module that blocks 5GHz (or 2.4GHz) Wi-Fi connects at the driver level...
- **BandLock.ko** — Compiled kernel module (binary)
- **BandLock.mod.c** — include <linux/module.h include <linux/build-salt.h include <linux/vermagic.h include <linux/compiler.h
- **BandLock.mod.o** — (no leading comment found — content not summarized)
- **BandLock.o** — (no leading comment found — content not summarized)
- **Makefile** — (no leading comment found — content not summarized)
- **Module.symvers** — (no leading comment found — content not summarized)
- **modules.order** — (no leading comment found — content not summarized)
- **wlan_drv_gen4m.ko** — Compiled kernel module (binary)

#### `android/app/src/main/cc/Encoder/`

- **Encoder.cc** — Encoder.cc — UIMD helper lib wrapping vendored x265 HEVC encoder...

#### `android/app/src/main/cc/FocusTracker/`

- **FocusBroadcastReceiver.java** — FocusBroadcastReceiver.java Registers a real TaskStackListener (compiled against fake stubs) with ActivityTaskManager Prints package name...
- **Socket.cc** — Socket.cc Loaded into FocusBroadcastReceiver process as FocusSocket.so On load: renames process to arg1 (from /proc/self/cmdline)...
- **build.sh** — !/bin/bash build.sh Compiles fake stubs, then FocusBroadcastReceiver.java against them...
- **main.cc** — main.cc Runs 3 threads: FBR owner, command socket manager...

#### `android/app/src/main/cc/FocusTracker/build/`

- **FBR.dex** — Dalvik executable (binary)
- **Focus** — (no leading comment found — content not summarized)
- **FocusSocket.so** — Compiled native shared library (binary)

#### `android/app/src/main/cc/FocusTracker/out/`

- **FocusBroadcastReceiver$FocusListener.class** — Compiled Java bytecode (binary)
- **FocusBroadcastReceiver.class** — Compiled Java bytecode (binary)

#### `android/app/src/main/cc/FocusTracker/stubOut/`


#### `android/app/src/main/cc/FocusTracker/stubOut/android/`


#### `android/app/src/main/cc/FocusTracker/stubOut/android/app/`

- **IActivityTaskManager$Stub.class** — Compiled Java bytecode (binary)
- **IActivityTaskManager.class** — Compiled Java bytecode (binary)
- **ITaskStackListener$Stub.class** — Compiled Java bytecode (binary)
- **ITaskStackListener.class** — Compiled Java bytecode (binary)
- **TaskStackListener.class** — Compiled Java bytecode (binary)

#### `android/app/src/main/cc/FocusTracker/stubOut/android/os/`

- **ServiceManager.class** — Compiled Java bytecode (binary)

#### `android/app/src/main/cc/FocusTracker/stubs/`


#### `android/app/src/main/cc/FocusTracker/stubs/android/`


#### `android/app/src/main/cc/FocusTracker/stubs/android/app/`

- **IActivityTaskManager.java** — IActivityTaskManager.java FAKE compile-only stub of hidden android.app.IActivityTaskManager, never shipped in the dex
- **ITaskStackListener.java** — ITaskStackListener.java FAKE compile-only stub of hidden android.app.ITaskStackListener, never shipped in the dex
- **TaskStackListener.java** — TaskStackListener.java FAKE compile-only stub of hidden android.app.TaskStackListener, never shipped in the dex

#### `android/app/src/main/cc/FocusTracker/stubs/android/os/`

- **ServiceManager.java** — ServiceManager.java FAKE compile-only stub of hidden android.os.ServiceManager, never shipped in the dex

#### `android/app/src/main/cc/FontEngine/`

- **FontEngine.cc** — FontEngine.cc — TTF → RGBA text rasterizer helper lib...
- **FontEngine.h** — (no leading comment found — content not summarized)
- **stb_truetype.h** — (no leading comment found — content not summarized)

#### `android/app/src/main/cc/FrameBlocker/`

- **.FrameBlocker.ko.cmd** — (no leading comment found — content not summarized)
- **.FrameBlocker.mod.o.cmd** — (no leading comment found — content not summarized)
- **.FrameBlocker.o.cmd** — (no leading comment found — content not summarized)
- **FrameBlocker.FreezeWorks.c.bak** — (no leading comment found — content not summarized)
- **FrameBlocker.c** — FrameBlocker.c — freeze via composer ion_fd swap...
- **FrameBlocker.ko** — Compiled kernel module (binary)
- **FrameBlocker.mod.c** — include <linux/module.h include <linux/build-salt.h include <linux/vermagic.h include <linux/compiler.h
- **FrameBlocker.mod.o** — (no leading comment found — content not summarized)
- **FrameBlocker.o** — (no leading comment found — content not summarized)
- **Makefile** — (no leading comment found — content not summarized)
- **Module.symvers** — (no leading comment found — content not summarized)
- **full.txt** — Text notes/README
- **modules.order** — (no leading comment found — content not summarized)
- **p.txt** — Text notes/README

#### `android/app/src/main/cc/GestureEngine/`

- **Classifier.cc** — Classifier.cc — GestureEngine's classification brain...
- **Classifier.h** — Classifier.h — declarations for GestureEngine's classification brain...
- **Types.h** — Types.h — shared data types for GestureEngine helper lib...
- **main.cc** — main.cc — GestureEngine helper lib entry (one-shot)...

#### `android/app/src/main/cc/LocalBlaster/`

LocalBlaster: too wide for 1 line, read `/android/app/src/main/cc/LocalBlaster/README.txt`

- **AutoStart.cc** — AutoStart.cc — skips the manual START questions: picks an interface by prefix, grabs MACs and jumps straight to BLASTING,
- **AutoStart.h** — AutoStart.h — declarations for the two auto-start paths: START_D_WLAN/START_D_AP command and the startup auto file.
- **BigChunk.cc** — BigChunk.cc — big mode (>500MB) sender helper: loads one 500MB chunk of the file into a fresh 505MB buffer.
- **BigChunk.h** — BigChunk.h — declaration of load_big_chunk (sender side of big-file mode).
- **BlastSend.cc** — BlastSend.cc — builds ethernet frames (or USB typed packets) for each lane and sends them: handshake 0x9999,
- **BlastSend.h** — BlastSend.h — declarations for the blast_* functions that put one payload on the wire (pcap or USB).
- **CashMem.cc** — CashMem.cc — talks to the CASHMEM daemon: fetches shared-memory fds, maps all 10 streaming blocks,
- **CashMem.h** — CashMem.h — StreamBlock struct, the shared streaming blocks (video/audio/clip/vd/notif in+out), their locks,
- **Commands.cc** — Commands.cc — runs every incoming socket message: command lines go through the mode state machine
- **Commands.h** — Commands.h — declarations for the two socket data handlers: command socket lines and message socket payloads.
- **Config.h** — Config.h — every #define constant shared by the LocalBlaster files (ethertypes, paths, stream sizes, USB types, file-transfer sizes).
- **FileRecv.cc** — FileRecv.cc — receiver timer: checks the current batch every 5ms, sends BOK/DN when it is complete,
- **FileRecv.h** — FileRecv.h — declaration of the 5ms timer thread that drives batch confirmation (BOK/DN), repair requests (PR) and PC pings.
- **FileSend.cc** — FileSend.cc — file-transfer sender: loads the file, blasts one batch of packets per call, controls the send thread
- **FileSend.h** — FileSend.h — sender side of file transfer: send thread control, data packet builder, batch sender.
- **Globals.cc** — Globals.cc — defines the shared state variables declared in Globals.h and resets the file-transfer ones.
- **Globals.h** — Globals.h — extern declarations of the shared state used by many LocalBlaster files
- **HashDisk.cc** — HashDisk.cc — receiver workers: one thread verifies XXH64 of each packet, the next batches verified packets
- **HashDisk.h** — HashDisk.h — receiver pipeline: HashTask/DiskTask structs, their queues + worker thread state, and the two worker functions.
- **Listener.cc** — Listener.cc — the receive loop: reads packets from pcap or USB, sorts them by lane (message, stream, file data,
- **Listener.h** — Listener.h — declaration of the sniff/receive thread that reads packets (pcap or USB) and routes them by ethertype and mode.
- **MacParse.cc** — MacParse.cc — turns text into numbers/MACs and reads MACs from the kernel or receiver.txt.
- **MacParse.h** — MacParse.h — declarations for mac/number parsing helpers and interface mac lookup.
- **Main.cc** — Main.cc — daemon entry: makes the socket dir + both listening sockets, starts the background threads,
- **ModeState.cc** — ModeState.cc — owns the global state machine variable "mode" and turns it into a readable name.
- **ModeState.h** — ModeState.h — the Mode enum (daemon state machine) plus the global mode variable and mode_name().
- **Pack24.cc** — Pack24.cc — packs/unpacks 24-bit big-endian numbers used in the file-transfer packet headers.
- **Pack24.h** — Pack24.h — declarations for the 24-bit big-endian pack/unpack helpers.
- **PcapLink.cc** — PcapLink.cc — owns the libpcap capture + transmit handles and everything that lists, finds or opens interfaces.
- **PcapLink.h** — PcapLink.h — declarations for the libpcap wire: handles, safe send, interface list/find/open.
- **PipeLink.cc** — PipeLink.cc — wire over the NetCon pipe socket: each typed packet travels as [type][len hi][len lo][data],
- **PipeLink.h** — PipeLink.h — declarations for the NetCon pipe wire: USB-style send/recv plus the startup call that plugs it in.
- **README.txt** — Text documentation
- **SendAll.cc** — SendAll.cc — everything that writes text to connected unix-socket clients: reliable send, best-effort send,
- **SendAll.h** — SendAll.h — declarations for socket send helpers and client broadcast/log helpers.
- **SpeedTest.cc** — SpeedTest.cc — two-phase link speed test (forward then backward, 5s flood each) on its own wire lane.
- **SpeedTest.h** — SpeedTest.h — speed test state (0x9996 / USB 0x04 lane) + the sender and packet handler.
- **StreamRecv.cc** — StreamRecv.cc — receives stream frames: reassembles chunks per stream type, then a writer thread drops each
- **StreamRecv.h** — StreamRecv.h — incoming stream side: async ring-writer queue (owned here, started by Main) and its functions.
- **StreamSend.cc** — StreamSend.cc — sends stream frames: reads new frames from an outgoing ring, chops them into chunks and blasts
- **StreamSend.h** — StreamSend.h — outgoing stream side: async sender job queue (owned here, started by Main) and its functions.
- **Unfinished.cc** — Unfinished.cc — resume support: saves/reads/deletes unfinishedN.txt files, saves partial downloads to disk
- **Unfinished.h** — Unfinished.h — resume support: UnfinishedState struct and the unfinishedN.txt read/write/delete + resume + save functions.
- **UsbLink.cc** — UsbLink.cc — defines the USB link state: g_linkMode switches the wire between pcap (LOCAL) and usbc.so (USB).
- **UsbLink.h** — UsbLink.h — USB link mode state: LinkMode enum, g_linkMode and the usbc.so function pointers.
- **Watchdog.cc** — Watchdog.cc — background thread that aborts a file transfer idle for more than 10s, saves partial state
- **Watchdog.h** — Watchdog.h — declaration of the 10s idle watchdog thread for file transfers.
- **build.sh** — Shell build script

#### `android/app/src/main/cc/NetBlocker/`

- **.Main.o.cmd** — (no leading comment found — content not summarized)
- **.NetBlocker.ko.cmd** — (no leading comment found — content not summarized)
- **.NetBlocker.mod.o.cmd** — (no leading comment found — content not summarized)
- **.NetBlocker.o.cmd** — (no leading comment found — content not summarized)
- **Main.c** — NetBlocker.c — kernel module that drops traffic for blocked UIDs. Hook OUT (v4+v6): reads skb->sk->sk_uid, drops on list match (working)...
- **Main.o** — (no leading comment found — content not summarized)
- **Makefile** — (no leading comment found — content not summarized)
- **Module.symvers** — (no leading comment found — content not summarized)
- **NetBlocker.ko** — Compiled kernel module (binary)
- **NetBlocker.mod.c** — include <linux/module.h include <linux/build-salt.h include <linux/vermagic.h include <linux/compiler.h
- **NetBlocker.mod.o** — (no leading comment found — content not summarized)
- **NetBlocker.o** — (no leading comment found — content not summarized)
- **modules.order** — (no leading comment found — content not summarized)

#### `android/app/src/main/cc/NetCon/`

- **CMakeLists.txt** — CMakeLists.txt Standalone build for netcon daemon (PC + Android)...
- **Config.cc** — Config.cc Parses key=value lines from config.txt into a Config struct. Called once by Main.cc at startup...
- **Config.h** — Config.h Holds runtime config loaded from /data/admin/Configuration/NetCon/config.txt...
- **Daemon.cc** — Daemon.cc Implements Daemon: window scheduler picks a random ping per 5-min window, tries TCP connect to peer...
- **Daemon.h** — Daemon.h netcon daemon: TCP link with peer over tailscale + unix socket for local apps...
- **Main.cc** — Main.cc Entry point for netcon standalone daemon. Loads config, boots Daemon, handles SIGINT/SIGTERM for clean shutdown...
- **SocketManager.cc** — SocketManager.cc Implements SocketManager: creates parent dir, binds unix socket, accepts clients, spawns a reader thread per client...
- **SocketManager.h** — SocketManager.h Unix socket server for netcon. Owns /data/admin/NetCon/pipe...
- **build.sh** — !/bin/sh build.sh Quick standalone build of netcon. Globs all *.cc in this folder...
- **netcon** — (no leading comment found — content not summarized)
- **setup.sh** — !/bin/sh setup.sh One-shot netcon setup for Android (run as root). Usage: sh setup.sh <authkey> <peer_hostname

#### `android/app/src/main/cc/NetCon/bin/`

- **tailscale** — (no leading comment found — content not summarized)
- **tailscaled** — (no leading comment found — content not summarized)

#### `android/app/src/main/cc/ProcTracker/`

- **.Main.o.cmd** — (no leading comment found — content not summarized)
- **.ProcTracker.ko.cmd** — (no leading comment found — content not summarized)
- **.ProcTracker.mod.o.cmd** — (no leading comment found — content not summarized)
- **.ProcTracker.o.cmd** — (no leading comment found — content not summarized)
- **Main.c** — ProcTracker/Main.c — hooks fork/exec/exit; feeds events via /proc/pp...
- **Main.o** — (no leading comment found — content not summarized)
- **Makefile** — (no leading comment found — content not summarized)
- **Module.symvers** — (no leading comment found — content not summarized)
- **ProcTracker.ko** — Compiled kernel module (binary)
- **ProcTracker.mod.c** — include <linux/module.h include <linux/build-salt.h include <linux/vermagic.h include <linux/compiler.h
- **ProcTracker.mod.o** — (no leading comment found — content not summarized)
- **ProcTracker.o** — (no leading comment found — content not summarized)
- **modules.order** — (no leading comment found — content not summarized)

#### `android/app/src/main/cc/ProcTracker/.tmp_versions/`

- **ProcTracker.mod** — (no leading comment found — content not summarized)

#### `android/app/src/main/cc/SSHelper/`

- **.SSHelper.ko.cmd** — (no leading comment found — content not summarized)
- **.SSHelper.mod.o.cmd** — (no leading comment found — content not summarized)
- **.SSHelper.o.cmd** — (no leading comment found — content not summarized)
- **Makefile** — (no leading comment found — content not summarized)
- **Module.symvers** — (no leading comment found — content not summarized)
- **SSHelper.c** — SSHelper — kernel module that kretprobes getname_flags post-return...
- **SSHelper.ko** — Compiled kernel module (binary)
- **SSHelper.mod.c** — include <linux/module.h include <linux/build-salt.h include <linux/vermagic.h include <linux/compiler.h
- **SSHelper.mod.o** — (no leading comment found — content not summarized)
- **SSHelper.o** — (no leading comment found — content not summarized)
- **modules.order** — (no leading comment found — content not summarized)

#### `android/app/src/main/cc/SSHelper/.tmp_versions/`

- **SSHelper.mod** — (no leading comment found — content not summarized)

#### `android/app/src/main/cc/SecureBox/`

- **.Crypto.o.cmd** — (no leading comment found — content not summarized)
- **.Main.o.cmd** — (no leading comment found — content not summarized)
- **.SecureBox.ko.cmd** — (no leading comment found — content not summarized)
- **.SecureBox.mod.o.cmd** — (no leading comment found — content not summarized)
- **.SecureBox.o.cmd** — (no leading comment found — content not summarized)
- **Crypto.c** — Crypto.c — vendored AES-256 ECB core for SecureBox. Pure C, no kernel crypto API...
- **Crypto.h** — Crypto.h — vendored AES-256 ECB core for SecureBox. No kernel crypto API dependency...
- **Crypto.o** — (no leading comment found — content not summarized)
- **Main.c** — Main.c — SecureBox kernel module, step 1 skeleton...
- **Main.o** — (no leading comment found — content not summarized)
- **Makefile** — (no leading comment found — content not summarized)
- **Module.symvers** — (no leading comment found — content not summarized)
- **SecureBox.ko** — Compiled kernel module (binary)
- **SecureBox.mod.c** — include <linux/module.h include <linux/build-salt.h include <linux/vermagic.h include <linux/compiler.h
- **SecureBox.mod.o** — (no leading comment found — content not summarized)
- **SecureBox.o** — (no leading comment found — content not summarized)
- **modules.order** — (no leading comment found — content not summarized)

#### `android/app/src/main/cc/SecureBox/.tmp_versions/`

- **SecureBox.mod** — (no leading comment found — content not summarized)

#### `android/app/src/main/cc/SelSet/`

- **.SelSet.ko.cmd** — (no leading comment found — content not summarized)
- **.SelSet.mod.o.cmd** — (no leading comment found — content not summarized)
- **.SelSet.o.cmd** — (no leading comment found — content not summarized)
- **.SelSet.o.d** — (no leading comment found — content not summarized)
- **Makefile** — (no leading comment found — content not summarized)
- **Module.symvers** — (no leading comment found — content not summarized)
- **SelSet.c** — SelSet.c — force-change SELinux SID and/or uid of a running process...
- **SelSet.ko** — Compiled kernel module (binary)
- **SelSet.mod.c** — include <linux/module.h include <linux/build-salt.h include <linux/vermagic.h include <linux/compiler.h
- **SelSet.mod.o** — (no leading comment found — content not summarized)
- **SelSet.o** — (no leading comment found — content not summarized)
- **modules.order** — (no leading comment found — content not summarized)

#### `android/app/src/main/cc/SelSet/.tmp_versions/`

- **SelSet.mod** — (no leading comment found — content not summarized)

#### `android/app/src/main/cc/SignalShield/`

- **.Main.o.cmd** — (no leading comment found — content not summarized)
- **.SignalShield.ko.cmd** — (no leading comment found — content not summarized)
- **.SignalShield.mod.o.cmd** — (no leading comment found — content not summarized)
- **.SignalShield.o.cmd** — (no leading comment found — content not summarized)
- **Main.c** — SignalShield — kernel module: silently drops ALL signals sent to a target process (matched by comm or cmdline, like idm)...
- **Main.o** — (no leading comment found — content not summarized)
- **Makefile** — (no leading comment found — content not summarized)
- **Module.symvers** — (no leading comment found — content not summarized)
- **SignalShield.ko** — Compiled kernel module (binary)
- **SignalShield.mod.c** — include <linux/module.h include <linux/build-salt.h include <linux/vermagic.h include <linux/compiler.h
- **SignalShield.mod.o** — (no leading comment found — content not summarized)
- **SignalShield.o** — (no leading comment found — content not summarized)
- **modules.order** — (no leading comment found — content not summarized)

#### `android/app/src/main/cc/SignalShield/.tmp_versions/`

- **SignalShield.mod** — (no leading comment found — content not summarized)

#### `android/app/src/main/cc/SoundEngine/`

- **Main.cc** — Main.cc — SoundEngine JNI lib. Decodes mp3 via vendored minimp3 into raw PCM s16, streams through AAudio on notification usage...
- **minimp3.h** — ifndef MINIMP3_H define MINIMP3_H
- **minimp3_ex.h** — ifndef MINIMP3_EXT_H define MINIMP3_EXT_H

#### `android/app/src/main/cc/USBC/`

- **.Connector.ko.cmd** — (no leading comment found — content not summarized)
- **.Connector.mod.o.cmd** — (no leading comment found — content not summarized)
- **.Connector.o.cmd** — (no leading comment found — content not summarized)
- **Connector.c** — Connector.c — standalone USB composite gadget "connector", trial...
- **Connector.ko** — Compiled kernel module (binary)
- **Connector.mod.c** — include <linux/module.h include <linux/build-salt.h include <linux/vermagic.h include <linux/compiler.h
- **Connector.mod.o** — (no leading comment found — content not summarized)
- **Connector.o** — (no leading comment found — content not summarized)
- **Makefile** — (no leading comment found — content not summarized)
- **Module.symvers** — (no leading comment found — content not summarized)
- **modules.order** — (no leading comment found — content not summarized)
- **phone_usbc_tester_dyn** — (no leading comment found — content not summarized)
- **usbc.c** — usbc.c — Android userspace implementation of usbc.h...
- **usbc.h** — usbc.h — shared interface for the USB bulk transport layer. Same 4 functions on Android and PC...
- **usbc.so** — Compiled native shared library (binary)

#### `android/app/src/main/cc/USBC/.tmp_versions/`

- **Connector.mod** — (no leading comment found — content not summarized)

#### `android/app/src/main/cc/backup/backup/`

- **CheckPaths.cc** — CheckPaths.cc: checks the given paths exist on the device. Takes any number of paths, all must exist.. Prints which path is missing.
- **CheckPaths.h** — CheckPaths.h: declares CheckPaths. Used by main.cc. pragma once include <string include <vector
- **CopyTree.cc** — CopyTree.cc: copies every path to /data/admin/tmp/<name>/<path> (full path mirrored)...
- **CopyTree.h** — CopyTree.h: declares CopyTree. Used by main.cc. pragma once include <string include <vector
- **Manifest.cc** — Manifest.cc: writes /data/admin/tmp/<name>/manifest.txt, 1 line per entry...
- **Manifest.h** — Manifest.h: declares Manifest. Used by main.cc. pragma once include <string include <vector
- **README.txt** — Text notes/README
- **ScanInfo.cc** — ScanInfo.cc: counts files, folders and total size of the given paths. Prints the info for each path and the total...
- **ScanInfo.h** — ScanInfo.h: declares ScanInfo. Used by main.cc. pragma once include <string include <vector
- **ZipStore.cc** — ZipStore.cc: builds /data/admin/backup/<name>.zip from /data/admin/tmp/<name>. Store only (no compression)...
- **ZipStore.h** — ZipStore.h: declares ZipStore. Used by main.cc. pragma once include <string
- **build.sh** — !/bin/bash build.sh — compiles main.cc, CheckPaths.cc, ScanInfo.cc, CopyTree.cc, Manifest.cc...
- **main.cc** — main.cc: entry point of the backup daemon. Takes: name, then any number of paths to back up...

#### `android/app/src/main/cc/backup/restore/`

- **ApplyMeta.cc** — ApplyMeta.cc: sets owner, group, permissions and selinux context from the manifest...
- **ApplyMeta.h** — ApplyMeta.h: declares CutContext and ApplyMeta. Used by main.cc. pragma once include <string include <vector include "ManifestRead.h"
- **ManifestRead.cc** — ManifestRead.cc: parses manifest.txt text into lines. Line shape is: path perms owner:group context...
- **ManifestRead.h** — ManifestRead.h: declares ManifestLine and ManifestRead. Used by main.cc and ApplyMeta.h. pragma once include <string include <vector
- **NameMap.cc** — NameMap.cc: turns an app uid number (10228) into a name (u0_a228). Fills the * in manifest owner and group fields with that name...
- **NameMap.h** — NameMap.h: declares AppName, ToUid, ToGid. Used by main.cc and ApplyMeta.cc. pragma once include <string include <sys/types.h
- **README.txt** — Text notes/README
- **ZipRead.cc** — ZipRead.cc: reads a store-only zip made by backup. Puts every entry back in its original place (a/b -> /a/b)...
- **ZipRead.h** — ZipRead.h: declares ZipManifestText and ZipExtract. Used by main.cc. pragma once include <string
- **build.sh** — !/bin/bash build.sh — compiles main.cc, NameMap.cc, ManifestRead.cc, ZipRead.cc...
- **main.cc** — main.cc: entry point of the restore daemon. Takes: zipPath, selinux context, app uid number...

#### `android/app/src/main/cc/hooker/`

- **AdminHook.c** — AdminHook.c — Stage 4b of the on-demand process injection kernel module...
- **AdminHook.mod.c** — include <linux/module.h include <linux/build-salt.h include <linux/vermagic.h include <linux/compiler.h

#### `android/app/src/main/cc/hooker/bootart/`

- **bootart.c** — bootart.c — AdminHook test payload for hooking boot.art methods. Hooks Character.isDigit / isLetter / isWhitespace (java.lang, boot.art)...

#### `android/app/src/main/cc/hooker/ref/`

- **README.md** — AdminHook — Kernel-Level Java Method Hooker
- **ah.c** — ah.c — inject payload for AdminHook. Comprehensive reference template...
- **bootart.c** — bootart.c — AdminHook test payload for hooking boot.art methods. Hooks Character.isDigit / isLetter / isWhitespace (java.lang, boot.art)...

#### `android/app/src/main/cc/idm/`

- **.idm.ko.cmd** — (no leading comment found — content not summarized)
- **.idm.mod.o.cmd** — (no leading comment found — content not summarized)
- **.idm.o.cmd** — (no leading comment found — content not summarized)
- **.main.o.cmd** — (no leading comment found — content not summarized)
- **Makefile** — (no leading comment found — content not summarized)
- **Module.symvers** — (no leading comment found — content not summarized)
- **idm.ko** — Compiled kernel module (binary)
- **idm.mod.c** — include <linux/module.h include <linux/build-salt.h include <linux/vermagic.h include <linux/compiler.h
- **idm.mod.o** — (no leading comment found — content not summarized)
- **idm.o** — (no leading comment found — content not summarized)
- **main.c** — idm.c Kernel module: finds a running process by comm name. Stage 14 — match by full cmdline (get_cmdline) in addition to comm...
- **main.o** — (no leading comment found — content not summarized)
- **modules.order** — (no leading comment found — content not summarized)

#### `android/app/src/main/cc/nanosvg/`

- **nanosvg.h** — (no leading comment found — content not summarized)
- **nanosvgrast.h** — (no leading comment found — content not summarized)

#### `android/app/src/main/cc/nanosvg/nanosvg/`

- **nanosvg.h** — (no leading comment found — content not summarized)
- **nanosvgrast.h** — (no leading comment found — content not summarized)

#### `android/app/src/main/cc/secontext/`

- **ByteReader.cc** — ByteReader.cc: reads little-endian numbers (16-bit and 32-bit) out of a byte list. Shared by ZipReader and ManifestReader.
- **ByteReader.h** — ByteReader.h: declares ReadU16 and ReadU32. pragma once
- **ContextBuilder.cc** — ContextBuilder.cc: builds the full u:r:DOMAIN:s0:c... text...
- **ContextBuilder.h** — ContextBuilder.h: declares BuildContext. pragma once
- **ManifestReader.cc** — ManifestReader.cc: reads targetSdk out of a binary AndroidManifest.xml (the bytes from ZipReader)...
- **ManifestReader.h** — ManifestReader.h: declares ReadTargetSdk. pragma once
- **PackageReader.cc** — PackageReader.cc: gets uid, priv yes/no and signing cert of one package from /data/system/packages.xml...
- **PackageReader.h** — PackageReader.h: declares PackageInfo and ReadPackageInfo. pragma once
- **README.txt** — Text notes/README
- **RuleLoader.cc** — RuleLoader.cc: reads the phone's seapp_contexts files (plat, system_ext, product, vendor, odm) into one rule list...
- **RuleLoader.h** — RuleLoader.h: declares LoadRules. pragma once
- **RuleMatcher.cc** — RuleMatcher.cc: walks the sorted rules and gives the first one that fits the app. Every key a rule has must match (AND)...
- **RuleMatcher.h** — RuleMatcher.h: declares AppFacts (what we know about one app) and FindRule. pragma once
- **RuleSorter.cc** — RuleSorter.cc: sorts seapp_contexts rules in Android's precedence order (first match wins later)...
- **RuleSorter.h** — RuleSorter.h: declares SortRules. pragma once
- **SeappRule.cc** — SeappRule.cc: reads one seapp_contexts line into a SeappRule with every key...
- **SeappRule.h** — SeappRule.h: declares SeappRule (one seapp_contexts rule) and ReadSeappRule. pragma once
- **SeinfoFinder.cc** — SeinfoFinder.cc: turns an app's signing cert into its seinfo tag (platform, media, bluetooth...)...
- **SeinfoFinder.h** — SeinfoFinder.h: declares FindSeinfo. pragma once
- **UidName.cc** — UidName.cc: turns an app uid into the user name seapp_contexts rules use...
- **UidName.h** — UidName.h: declares UidToUserName. pragma once
- **ZipReader.cc** — ZipReader.cc: pulls one file out of a zip (like base.apk) and unpacks it...
- **ZipReader.h** — ZipReader.h: declares ReadZipEntry. pragma once
- **build.sh** — !/bin/bash build.sh: builds secontext for the phone (arm64, Android level 24) into the build folder...
- **main.cc** — main.cc: secontext entry point, reads two args (packageName and apkPath) and prints the full SELinux context. Runs on the phone as root.

#### `android/app/src/main/cc/sysrw/`

- **.sysrw.ko.cmd** — (no leading comment found — content not summarized)
- **.sysrw.mod.o.cmd** — (no leading comment found — content not summarized)
- **.sysrw.o.cmd** — (no leading comment found — content not summarized)
- **Makefile** — (no leading comment found — content not summarized)
- **Module.symvers** — (no leading comment found — content not summarized)
- **modules.order** — (no leading comment found — content not summarized)
- **sysrw.c** — sysrw.c — kernel module that clears SB_RDONLY on the ext4 superblock backing /system so userspace can remount it rw while the phone is...
- **sysrw.ko** — Compiled kernel module (binary)
- **sysrw.mod.c** — include <linux/module.h include <linux/build-salt.h include <linux/vermagic.h include <linux/compiler.h
- **sysrw.mod.o** — (no leading comment found — content not summarized)
- **sysrw.o** — (no leading comment found — content not summarized)

#### `android/app/src/main/cc/sysrw/.tmp_versions/`

- **sysrw.mod** — (no leading comment found — content not summarized)

#### `android/app/src/main/kotlin/device/admin/`

- **AdminApplication.kt** — AdminApplication.kt — custom Android Application class for the admin app...
- **AlarmSocketBridge.kt** — AlarmSocketBridge.kt — thin JNI bridge to alarmSocket.cc...
- **AlertMode.kt** — AlertMode.kt — find-your-phone scream. receives al:volume:seconds from PC...
- **AuthBridge.kt** — AuthBridge.kt — SecureBox kernel auth bridge...
- **AvalancheEngine.kt** — AvalancheEngine.kt — XXH3 64-bit file integrity engine for admin Android side...
- **BDLock.kt** — BDLock.kt — dormant Wi-Fi band-lock controller. NOT booted by EngineBrain...
- **Booster.kt** — Booster.kt — fire-and-forget kernel tuner...
- **Commands.kt** — Commands.kt — default fire-and-forget command executor for the admin app...
- **Compass.kt** — Compass.kt — reads the rotation sensor and keeps the latest heading in degrees (0 = north).
- **Connections.kt** — Connections.kt — logic for the wireless ADB "Connections" page. Port is read with `getprop service.adb.tls.port`...
- **Daemons.kt** — Daemons.kt — Daemons page backend. Reads /data/admin/daemons/Daemons.list, parses every name="..." field, exposes them to Dart...
- **Daemonsocket.kt** — DaemonSocket.kt — bridge only. All real unix domain socket connect/send receive logic now lives in native DaemonSocketManager.cc (JNI)...
- **DeniedUI.kt** — DeniedUI.kt — plain Activity shown when esclator reports HOLD...
- **EngineBrain.kt** — EngineBrain.kt — the immortal brain of the admin app. boots hotspot listeners, trust receivers, inotify watcher, and protocol manager...
- **FileManagerBridge.kt** — FileManagerBridge.kt — thin bridge to FileManagerSocket.cc (JNI)...
- **FileTransferManager.kt** — FileTransferManager.kt — owns the fo protocol file sending flow (v1 simple)...
- **FocusTracker.kt** — FocusTracker.kt — pure forwarder. Focus tracking lives in the external Focus daemon (main.cc + FocusSocket.so)...
- **HotspotManager.kt** — HotspotManager.kt — owns everything hotspot related...
- **IconManagerBridge.kt** — IconManagerBridge.kt — Kotlin side of IconManager JNI bridge...
- **LineTouch.kt** — LineTouch.kt — pure math for one drawn line: which half a point is in, touching the line, which half is faced.
- **LocationRem.kt** — LocationRem.kt — saves and loads location reminders (name + many lines, each with a picked side + optional description) in a text file.
- **LocationTracker.kt** — LocationTracker.kt — watches GPS + compass, fires notif + 3s vibration when you touch any line of a saved reminder while facing that line's picked half.
- **LogStore.kt** — LogStore.kt — singleton log store. Holds the message list permanently in Kotlin. EngineBrain calls push() to add logs...
- **MainActivity.kt** — MainActivity — Compose host for the admin Android app...
- **MusicTileService.kt** — MusicTileService.kt — Quick Settings tile for the admin app. Shows a "Music" tile in the quick panel with a play icon...
- **NotifManagerBridge.kt** — NotifManagerBridge.kt — thin JNI bridge to NotificationManager.cc...
- **NotifTracker.kt** — NotifTracker.kt — listens to ALL incoming notifications via the public NotificationListenerService API (no root needed...
- **NotificationSoundPlayer.kt** — NotificationSoundPlayer.kt — plays a random mp3 from /data/admin/Sounds on every notification...
- **PasswordManager.kt** — Manages the admin app's master password using plain SHA-512 hashing...
- **PermissionsRegistry.kt** — Comprehensive Android permissions catalog for the admin app...
- **Process.kt** — Process.kt — owns the Process page backend...
- **ProtocolManager.kt** — Handles all incoming protocol messages from the PC and dancer side. Routes commands: echo, drq, hot, rrr, and hcd to their handlers...
- **ReminderSocketBridge.kt** — ReminderSocketBridge.kt — thin JNI bridge to ReminderSocket.cc...
- **Reminders.kt** — Reminders.kt — xml holds only {name, desc}...
- **SOCTweaker.kt** — SOCTweaker.kt — owns ALL soc-level tweaks for the admin app...
- **SUS.kt** — SUS.kt — thin JNI bridge to SU.cc. Owns the /data/admin/su unix socket listener. AdminApplication starts it before firing esclator...
- **ScreenLockReceiver.kt** — ScreenLockReceiver.kt — BroadcastReceiver for screen lock + unlock events...
- **ScreenShot.kt** — ScreenShot.kt — checks if sshook, cliphook.so and focus.so are loaded in system_server by reading /proc/<pid>/maps...
- **Shell.kt** — Shell.kt — drop-in replacement for libsu's Shell.cmd API over /data/admin/almighty/su...
- **SocketManager.kt** — SocketManager.kt — bridge between SocketManager.cc and the rest of Kotlin...
- **SoundEngineBridge.kt** — SoundEngineBridge.kt — thin JNI door to SoundEngine.so (vendored minimp3 + AAudio)...
- **StopTileService.kt** — StopTileService.kt — Quick Settings tile that stops any running UIMD lib...
- **TouchEventBridge.kt** — TouchEventBridge.kt — Kotlin side of TouchSocket.cc JNI bridge. Loads native library at class init...
- **VolumeController.kt** — VolumeController.kt — logic for volume, DND, and vibration control. Talks to AudioManager for STREAM_MUSIC volume get/set...

#### `android/app/src/main/kotlin/device/admin/APKManager/`

- **APKManager.kt** — APKManager.kt — startup + shared helpers for the Apps/Process feature. Holds appContext, uid lookups and init() that loads every list...
- **AppVolume.kt** — AppVolume.kt — per-app music volume presets. Owns its disk file, RAM map, load, save and apply...
- **Backup.kt** — Backup.kt — runs the backup daemon for one app and streams its output...
- **Blacklist.kt** — Blacklist.kt — the kill list. Owns its disk file, RAM set, load, add and remove. Focus.kt reads it to kill apps on blur.
- **Dependencies.kt** — Dependencies.kt — per-app dependency map (app -> restricted apps it frees on focus)...
- **Focus.kt** — Focus.kt — focus brain. Keeps the 3-slot focus ring and HOLD state...
- **Greylist.kt** — Greylist.kt — the freeze list (SIGSTOP on blur). Owns its disk file, RAM set, load, add and remove. Focus.kt reads it to stop/continue apps.
- **Icons.kt** — Icons.kt — app icon caches (base64 PNG + raw 96x96 RGBA). Owns both caches, getIconBase64 and decodeIconToRaw...
- **Imprisoned.kt** — Imprisoned.kt — the disabled-apps list. Owns its disk file, RAM set, load, imprison, unimprison, open and display list...
- **Locked.kt** — Locked.kt — the bypass guard list. Owns its disk file, RAM set, load, lock and unlock...
- **Protection.kt** — Protection.kt — the OOM-protect list. Owns its disk file, RAM set, load, add and remove. Focus.kt protects the pids of these apps on focus.
- **Redlist.kt** — Redlist.kt — the internet-block list. Owns its disk file, RAM set, load, add, remove and the /proc/nb block rules...
- **Restore.kt** — Restore.kt — restores one app's backup zip and streams the daemon output...
- **Scanner.kt** — Scanner.kt — reads installed apps and live processes, sends signals...
- **ZipList.kt** — ZipList.kt — lists one folder through the file manager daemon. Parses "[a.folder,b.file]", keeps folders and .zip files, folders first...

#### `android/app/src/main/kotlin/device/admin/APKManager/AutoKill/`

- **AutoKill.kt** — AutoKill.kt — per-app auto-kill timers (seconds). Owns disk file, RAM map, active-counter tracking; fire/pause drive AutoKillHelperBridge + AutoKillNotif...
- **AutoKillHelperBridge.kt** — AutoKillHelperBridge.kt — thin JNI bridge to AutoKillHelper.cc...
- **AutoKillNotif.kt** — AutoKillNotif.kt — owns the "Remaining time for X" notification, polled every 1s...

#### `android/app/src/main/kotlin/device/admin/MapView/`

- **CompassHeading.kt** — CompassHeading.kt — heading provider fed by Compass, always TrueNorth.
- **GpsEngine.kt** — GpsEngine.kt — own MapLibre location engine, asks Android's gps chip first and uses network only when gps is silent.
- **MapFiles.kt** — MapFiles.kt — checks that the offline map files really exist on the phone.
- **MapHost.kt** — MapHost.kt — shows the offline map, blue dot, tapped points and shaded halves.
- **MapLocation.kt** — MapLocation.kt — turns on the blue location dot and makes the camera follow the phone.
- **MapMode.kt** — MapMode.kt — saves and loads the map dark/light mode as a tiny text file.
- **MapPaths.kt** — MapPaths.kt — holds the phone path of the offline map style file.
- **MapStylePick.kt** — MapStylePick.kt — picks which style file to load, falls back to the other mode if the wanted file is missing.

#### `android/app/src/main/kotlin/device/admin/ui/`

- **ActivityScreen.kt** — ActivityScreen.kt — real-time log feed, hotspot toggle + randomize, CM/MS daemon mode pill, and send-to-PC input...
- **BDLockScreen.kt** — BDLockScreen.kt — UI for per-SSID band lock...
- **Colors.kt** — Colors.kt — shared color palette for all device.admin UI screens. Single source of truth for CyanAccent, DarkBg, CardBg, RedAcc, GreenAcc...
- **ConnectionsScreen.kt** — ConnectionsScreen.kt — wireless ADB debug screen. toggle, ip/port, pair, paired devices list, Connection Trial + ADB Devices dialog...
- **DaemonsScreen.kt** — DaemonsScreen.kt — Daemons screen UI. Loads daemon names from Daemons.parseNames() on launch...
- **DashboardScreen.kt** — DashboardScreen.kt — main dashboard after unlock...
- **Enforcement.kt** — EnforcementScreen.kt — UI for hotspot enforce flag...
- **FileManagerScreen.kt** — FileManagerScreen.kt — split-screen file manager. Left=Phone, Right=PC. Phone listings via FileManagerBridge.request()...
- **MainScreen.kt** — MainScreen.kt — root Compose entry point. manages verify/dashboard state. Shows VerifyScreen first, then DashboardScreen after unlock...
- **PermissionsScreen.kt** — PermissionsScreen.kt — displays all app permissions grouped by category...
- **ProcessScreen.kt** — ProcessScreen.kt — Process manager UI. Lists all running processes (pid + SELinux label + name) from Process.getProcesses()...
- **SOCScreen.kt** — SOCScreen.kt — SOC Tweaker UI. Collapsing appbar with glowing cyan orb. Live snapshot chips for Governor/GPU DVFS/PPM...
- **ScreenShotScreen.kt** — ScreenShotScreen.kt — read-only status cards for screenshot restriction, clipboard hook and focus injection hooks...
- **SplashScreen.kt** — SplashScreen.kt — launcher Activity shown while loader/almighty boot chain runs. Polls bootState every 100ms...
- **TerminalScreen.kt** — TerminalScreen.kt — in-app root/system terminal. sends commands via MainActivity.execAs, shows history with mode badge + output...
- **TopicsScreen.kt** — TopicsScreen.kt — two-mode page: Tools (Topics + Stuffs) and Rem (Reminders)...
- **VerifyScreen.kt** — VerifyScreen.kt — password unlock screen. verifies via AuthBridge before granting access...
- **VolumeControlScreen.kt** — VolumeControlScreen.kt — UI for volume, DND, and vibration control. Volume slider reads/sets STREAM_MUSIC via VolumeController...

#### `android/app/src/main/kotlin/device/admin/ui/APKManagerScreen/`

- **APKManagerScreen.kt** — APKManagerScreen.kt — root screen of the Apps manager: top bar, Normal/System tabs, app list...
- **AddDependencySheet.kt** — AddDependencySheet.kt — checkbox picker of restricted apps to add as dependencies. Shows imprisoned, greylisted and redlisted apps only...
- **AppActionsSheet.kt** — AppActionsSheet.kt — long-press bottom sheet with all actions for one app...
- **AppIcon.kt** — AppIcon.kt — shows an app icon from a base64 PNG. Falls back to the android icon when there is none or decoding fails...
- **AppList.kt** — AppList.kt — lazy list of app rows. Gives each AppTile its app, volume max and callbacks. Used by APKManagerScreen.kt.
- **AppTile.kt** — AppTile.kt — one app row: icon, name, status badges, package name. Long-press opens the actions sheet...
- **AutoKillDialog.kt** — AutoKillDialog.kt — dialog to set or remove an app's auto-kill timer. Toggle ON/OFF plus H/M/S fields with live validation...
- **BackupDialog.kt** — BackupDialog.kt — dialog for "Backup data": spinner while running, live daemon output...
- **DependenciesSheet.kt** — DependenciesSheet.kt — sheet listing the dependencies of one app. Each row can be removed, "+ Add" opens the picker...
- **FormatDuration.kt** — FormatDuration.kt — turns total seconds into an "Xh Ym Zs" text. Used by AppActionsSheet.kt and AutoKillDialog.kt.
- **ImprisonedScreen.kt** — ImprisonedScreen.kt — full screen list of imprisoned apps. Tap opens the app, long-press gives Unimprison and Dependencies...
- **README.txt** — Text notes/README
- **RestoreConfirmDialog.kt** — RestoreConfirmDialog.kt — "are you sure" step before a restore. Warns that current app data gets overwritten and shows the picked zip...
- **RestoreDialog.kt** — RestoreDialog.kt — dialog for "Restore data": spinner while running, live daemon output...
- **SheetItem.kt** — SheetItem.kt — one tappable text row inside a bottom sheet. Used by every sheet in this folder.
- **SignalSheet.kt** — SignalSheet.kt — nested sheet that sends a signal to one process. Lists SIGINT, SIGKILL, SIGCONT, SIGTERM, SIGSTOP...
- **VolumeDialog.kt** — VolumeDialog.kt — dialog to set or remove an app's volume preset. Toggle ON/OFF plus a slider up to the max music volume...
- **ZipPickerDialog.kt** — ZipPickerDialog.kt — small folder browser to pick a backup .zip. Starts at /data/admin/backup, folders open on tap, only .zip files show...

#### `android/app/src/main/kotlin/device/admin/ui/MapView/`

- **LineDrawScreen.kt** — LineDrawScreen.kt — full-screen map: every 2 tapped points = 1 line, tap the half you want for each line, Save.
- **LocationNameDialog.kt** — LocationNameDialog.kt — dialog shown when a location reminder is saved: name box + optional description box.
- **MapScreen.kt** — MapScreen.kt — Map page of the dashboard, shows the offline map full screen.

#### `android/app/src/main/res/`


#### `android/app/src/main/res/drawable/`

- **launch_background.xml** — Android resource/manifest XML

#### `android/app/src/main/res/drawable-v21/`

- **launch_background.xml** — Android resource/manifest XML

#### `android/app/src/main/res/layout/`

- **location_notif.xml** — location_notif.xml — layout of the location reminder notification: name big bold, description under it small light.

#### `android/app/src/main/res/mipmap-hdpi/`

- **ic_launcher.png** — Image asset

#### `android/app/src/main/res/mipmap-mdpi/`

- **ic_launcher.png** — Image asset

#### `android/app/src/main/res/mipmap-xhdpi/`

- **ic_launcher.png** — Image asset

#### `android/app/src/main/res/mipmap-xxhdpi/`

- **ic_launcher.png** — Image asset

#### `android/app/src/main/res/mipmap-xxxhdpi/`

- **ic_launcher.png** — Image asset

#### `android/app/src/main/res/raw/`

- **alarmd** — (no leading comment found — content not summarized)
- **almighty** — (no leading comment found — content not summarized)
- **autokillhelper.so** — Compiled native shared library (binary)
- **backup** — (no leading comment found — content not summarized)
- **blueconnect** — (no leading comment found — content not summarized)
- **blueconnectd** — (no leading comment found — content not summarized)
- **boost.sh** — Shell script
- **cashmem** — (no leading comment found — content not summarized)
- **clipmanager** — (no leading comment found — content not summarized)
- **conhelper** — (no leading comment found — content not summarized)
- **connector** — (no leading comment found — content not summarized)
- **daemons.list** — (no leading comment found — content not summarized)
- **encoder** — (no leading comment found — content not summarized)
- **esclator** — (no leading comment found — content not summarized)
- **fbr** — (no leading comment found — content not summarized)
- **filemanager** — (no leading comment found — content not summarized)
- **focus** — (no leading comment found — content not summarized)
- **focusocket** — (no leading comment found — content not summarized)
- **focustracker** — (no leading comment found — content not summarized)
- **fontengine** — (no leading comment found — content not summarized)
- **frameblocker** — (no leading comment found — content not summarized)
- **gestureengine** — (no leading comment found — content not summarized)
- **glasssnap** — (no leading comment found — content not summarized)
- **governor_tool.sh** — Shell script
- **gpu_control.sh** — Shell script
- **iconcancel.xml** — Android resource/manifest XML
- **iconsavelocally.xml** — Android resource/manifest XML
- **iconscreenshot.xml** — Android resource/manifest XML
- **iconsend2pc.xml** — Android resource/manifest XML
- **iconunblock.xml** — Android resource/manifest XML
- **iconvideo.xml** — Android resource/manifest XML
- **idm** — (no leading comment found — content not summarized)
- **keep.xml** — Android resource/manifest XML
- **launcher** — (no leading comment found — content not summarized)
- **libalarmsocket.so** — Compiled native shared library (binary)
- **libapp.so** — Compiled native shared library (binary)
- **libauthenticator.so** — Compiled native shared library (binary)
- **libavalancheengine.so** — Compiled native shared library (binary)
- **libdaemonsocketmanager.so** — Compiled native shared library (binary)
- **libfilemanager.so** — Compiled native shared library (binary)
- **libfocustracker.so** — Compiled native shared library (binary)
- **libiconmanager.so** — Compiled native shared library (binary)
- **libnotificationmanager.so** — Compiled native shared library (binary)
- **libprelauncher.so** — Compiled native shared library (binary)
- **libremindersocket.so** — Compiled native shared library (binary)
- **libshell.so** — Compiled native shared library (binary)
- **libsocketmanager.so** — Compiled native shared library (binary)
- **libsoundengine.so** — Compiled native shared library (binary)
- **libsu.so** — Compiled native shared library (binary)
- **libtouchsocket.so** — Compiled native shared library (binary)
- **loader** — (no leading comment found — content not summarized)
- **localblaster** — (no leading comment found — content not summarized)
- **metadata** — (no leading comment found — content not summarized)
- **modhelper** — (no leading comment found — content not summarized)
- **musicdaemon** — (no leading comment found — content not summarized)
- **netcon** — (no leading comment found — content not summarized)
- **netcon_setup.sh** — Shell script
- **notificationsound3.mp3** — (no leading comment found — content not summarized)
- **notificationsound4.mp3** — (no leading comment found — content not summarized)
- **notificationsound5.mp3** — (no leading comment found — content not summarized)
- **notificationsound6.mp3** — (no leading comment found — content not summarized)
- **notificationsound7.mp3** — (no leading comment found — content not summarized)
- **patternscreener** — (no leading comment found — content not summarized)
- **ppm_toggle.sh** — Shell script
- **prelauncher** — (no leading comment found — content not summarized)
- **preloader** — (no leading comment found — content not summarized)
- **protect** — (no leading comment found — content not summarized)
- **restore** — (no leading comment found — content not summarized)
- **secontext** — (no leading comment found — content not summarized)
- **signalshield** — (no leading comment found — content not summarized)
- **snapd** — (no leading comment found — content not summarized)
- **sshook.so** — Compiled native shared library (binary)
- **ssobserver.so** — Compiled native shared library (binary)
- **tailscale** — (no leading comment found — content not summarized)
- **tailscaled** — (no leading comment found — content not summarized)
- **touchserver** — (no leading comment found — content not summarized)
- **trackersocket.so** — Compiled native shared library (binary)
- **uimd** — (no leading comment found — content not summarized)
- **uimdstream** — (no leading comment found — content not summarized)
- **usbc** — (no leading comment found — content not summarized)
- **vcore_opp.sh** — Shell script

#### `android/app/src/main/res/values/`

- **styles.xml** — Android resource/manifest XML

#### `android/app/src/main/res/values-night/`

- **styles.xml** — Android resource/manifest XML

#### `android/app/src/main/res/xml/`

- **device_admin_policies.xml** — Android resource/manifest XML

#### `hidden-stubs/`

- **hidden-stubs.jar** — Java archive (binary)

#### `hidden-stubs/out/`


#### `hidden-stubs/out/android/`


#### `hidden-stubs/out/android/app/`

- **ITaskStackListener$Stub.class** — Compiled Java bytecode (binary)
- **ITaskStackListener.class** — Compiled Java bytecode (binary)

#### `hidden-stubs/src/`


#### `hidden-stubs/src/main/`


#### `hidden-stubs/src/main/java/`


#### `hidden-stubs/src/main/java/android/`


#### `hidden-stubs/src/main/java/android/app/`

- **ITaskStackListener.java** — ITaskStackListener.java — COMPILE-ONLY fake stub...

</details>