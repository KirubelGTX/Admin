# Builds native C++ shared library for the admin app:
# 'AvalancheEngine' — XXH3 64-bit file integrity hashing via JNI.
# Links against Android's liblog.
cmake_minimum_required(VERSION 3.4.1)
find_library( log-lib log )
add_library( AvalancheEngine SHARED
    src/main/cc/AvalancheEngine.cc )
target_link_libraries( AvalancheEngine ${log-lib} )
add_custom_command( TARGET AvalancheEngine POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:AvalancheEngine> ${CMAKE_SOURCE_DIR}/src/main/res/raw/libavalancheengine.so )

# Authenticator — JNI shared library. SecureBox auth client: derives AES-256 key
# from typed password, writes challenge to /proc/sb, verifies kernel reply.
# Called from AuthBridge.kt during app unlock.
add_library( Authenticator SHARED
    src/main/cc/Authenticator.cc )
target_link_libraries( Authenticator ${log-lib} )
add_custom_command( TARGET Authenticator POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:Authenticator> ${CMAKE_SOURCE_DIR}/src/main/res/raw/libauthenticator.so )
# DaemonSocketManager — JNI shared library owning real unix socket connections
# to LocalBlaster (command + message). Called from DaemonSocket.kt bridge.
add_library( DaemonSocketManager SHARED
    src/main/cc/DaemonSocketManager.cc )
target_link_libraries( DaemonSocketManager ${log-lib} )
add_custom_command( TARGET DaemonSocketManager POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:DaemonSocketManager> ${CMAKE_SOURCE_DIR}/src/main/res/raw/libdaemonsocketmanager.so )
# SocketManager — JNI shared library owning the unix socket at /data/admin/mainsocket.
# sendbacks all incoming data to all clients and notifies Kotlin via onDataReceived.
add_library( SocketManager SHARED
    src/main/cc/SocketManager.cc )
target_link_libraries( SocketManager ${log-lib} )
add_custom_command( TARGET SocketManager POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:SocketManager> ${CMAKE_SOURCE_DIR}/src/main/res/raw/libsocketmanager.so )

# FileManagerSocket — JNI shared library owning the unix socket connection to
# FileManager.cc's command socket. Called from FileManagerBridge.kt.
add_library( FileManagerSocket SHARED
    src/main/cc/FileManagerSocket.cc )
target_link_libraries( FileManagerSocket ${log-lib} )
add_custom_command( TARGET FileManagerSocket POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:FileManagerSocket> ${CMAKE_SOURCE_DIR}/src/main/res/raw/libfilemanager.so )

# ReminderSocket — JNI shared library that creates one unix socket per reminder,
# waits for PatternScreen's PATTERN_REC_SS / PATTERN_REC_FF result line, then
# calls back ReminderSocketBridge.onPatternResult(path, result) in Kotlin.
add_library( ReminderSocket SHARED
    src/main/cc/ReminderSocket.cc )
target_link_libraries( ReminderSocket ${log-lib} )
add_custom_command( TARGET ReminderSocket POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:ReminderSocket> ${CMAKE_SOURCE_DIR}/src/main/res/raw/libremindersocket.so )

# AlarmSocket — JNI shared library that owns the persistent connection to
# alarmd's command socket. Polls every 3s, reads lines, calls back
# AlarmSocketBridge.onAlarmMessage(line) in Kotlin. Called from Reminders.kt.
add_library( AlarmSocket SHARED
    src/main/cc/alarmSocket.cc )
target_link_libraries( AlarmSocket ${log-lib} )
add_custom_command( TARGET AlarmSocket POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:AlarmSocket> ${CMAKE_SOURCE_DIR}/src/main/res/raw/libalarmsocket.so )

# FocusTracker — JNI client for the external FocusTracker daemon's
# /data/admin/Focus/command socket. Connects + retries every 3s, reads
# pkg lines, calls FocusTracker.onFocusReceived in Kotlin. Called from FocusTracker.kt.
add_library( FocusTracker SHARED
    src/main/cc/FocusTrackerSocket.cc )
target_link_libraries( FocusTracker ${log-lib} )
add_custom_command( TARGET FocusTracker POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:FocusTracker> ${CMAKE_SOURCE_DIR}/src/main/res/raw/libfocustracker.so )


# ClipManager — standalone static executable. Bridges clipboard between the
# cliphook.c syssoc socket and LocalBlaster's command socket. Phone copies
# come from syssoc → sent to PC. PC frames arrive from LocalBlaster → written
# back to syssoc. No JNI, no Java daemon. Copied into res/raw/clipmanager.
add_executable( ClipManager
    src/main/cc/ClipManager.cc )
target_link_libraries( ClipManager ${log-lib} )
target_link_options( ClipManager PRIVATE
    -static-libstdc++
    -Wl,-rpath,/system/lib64
    -Wl,--dynamic-linker,/system/bin/linker64 )
add_custom_command( TARGET ClipManager POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:ClipManager>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/clipmanager
)


# IconManager — JNI shared library that writes app icon PNG bytes into icon_stream
# via CASHMEM and knocks LocalBlaster with STREAM_SEND icon. called from
# IconManagerBridge.kt whenever focus changes on Android.
add_library( IconManager SHARED
    src/main/cc/IconManager.cc )
target_link_libraries( IconManager ${log-lib} )
add_custom_command( TARGET IconManager POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:IconManager> ${CMAKE_SOURCE_DIR}/src/main/res/raw/libiconmanager.so )

# NotificationManager — JNI shared library that writes notification content into
# clip_stream and icon/image PNG bytes into video_stream via CASHMEM, then blasts
# cm:NT signal via LocalBlaster. called from NotifManagerBridge.kt.
add_library( NotificationManager SHARED
    src/main/cc/NotificationManager.cc )
target_link_libraries( NotificationManager ${log-lib} )
add_custom_command( TARGET NotificationManager POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:NotificationManager> ${CMAKE_SOURCE_DIR}/src/main/res/raw/libnotificationmanager.so )

# LocalBlaster — standalone static executable with vendored libpcap built in,
# not a shared lib like AvalancheEngine. gets copied into res/raw after build
# so it ships inside the APK.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build libpcap as static lib only" FORCE)
set(DISABLE_DBUS ON CACHE BOOL "We don't need D-Bus capture support" FORCE)
set(PCAP_TYPE "linux" CACHE STRING "Force Linux-style packet capture (AF_PACKET) since Android's NDK sysroot doesn't expose the headers libpcap's auto-detect checks for" FORCE)
# EXCLUDE_FROM_ALL — we only need the pcap_static library itself; libpcap's
# testprogs use getpass() which Android's Bionic libc doesn't support, and we
# don't need those test executables anyway. Excluding them from the default
# build means only pcap_static (pulled in as our real dependency) gets built.
add_subdirectory(src/main/cc/libpcap EXCLUDE_FROM_ALL)

add_executable( LocalBlaster
    src/main/cc/LocalBlaster.cc )

# Optimize daemon + XXH64 hashing aggressively.
target_compile_options( LocalBlaster PRIVATE -O3 )

target_include_directories( LocalBlaster PRIVATE    ${CMAKE_CURRENT_SOURCE_DIR}/src/main/cc
    ${CMAKE_CURRENT_SOURCE_DIR}/src/main/cc/libpcap
    ${CMAKE_CURRENT_BINARY_DIR}/src/main/cc/libpcap
)
target_link_libraries( LocalBlaster PRIVATE pcap_static dl )
target_link_options( LocalBlaster PRIVATE
    -static-libgcc
    -static-libstdc++
)
add_custom_command( TARGET LocalBlaster POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:LocalBlaster>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/localblaster
)
# MusicDaemon — standalone static executable, same pattern as LocalBlaster.
# gets copied into res/raw after build so it ships inside the APK.
add_executable( MusicDaemon
    src/main/cc/MusicDaemon.cc )
target_link_options( MusicDaemon PRIVATE -static )
add_custom_command( TARGET MusicDaemon POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:MusicDaemon>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/musicdaemon
)

# FileManager — standalone static executable, same pattern as MusicDaemon.
# gets copied into res/raw after build so it ships inside the APK.
add_executable( FileManager
    src/main/cc/FileManager.cc )
target_link_options( FileManager PRIVATE -static )
add_custom_command( TARGET FileManager POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:FileManager>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/filemanager
)

# alarmd — standalone static executable, same pattern as FileManager.
# owns every kernel wake alarm via timerfd on CLOCK_REALTIME_ALARM.
# gets copied into res/raw after build so it ships inside the APK.
add_executable( alarmd
    src/main/cc/alarmd.cc )
target_link_options( alarmd PRIVATE -static )
add_custom_command( TARGET alarmd POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:alarmd>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/alarmd
)


# CASHMEM — standalone static executable, same pattern as FileManager.
# Centralized Admin Shared Memory daemon. gets copied into res/raw after
# build so it ships inside the APK.
add_executable( CASHMEM
    src/main/cc/CASHMEM.cc )
target_link_options( CASHMEM PRIVATE -static )
add_custom_command( TARGET CASHMEM POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:CASHMEM>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/cashmem
)

# protect — standalone static executable, same pattern as CASHMEM.
# pid OOM-score protector with unix command socket, bind mounts, inotify.
# gets copied into res/raw after build so it ships inside the APK.
add_executable( protect
    src/main/cc/protect.cc )
target_link_options( protect PRIVATE -static )
add_custom_command( TARGET protect POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:protect>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/protect
)

# autokilld — standalone static executable, same pattern as protect.
# one-shot: argv pkg+seconds, waits, hard-kills the app if still alive.
add_executable( autokilld
    src/main/cc/autokilld.cc )
target_link_options( autokilld PRIVATE -static )
add_custom_command( TARGET autokilld POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:autokilld>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/autokilld
)

# TouchServer — standalone static executable, same pattern as FileManager.
# grabs touch+volume/power input, forwards to uinput ghosts, logs to socket.
# gets copied into res/raw after build so it ships inside the APK.
add_executable( TouchServer
    src/main/cc/TouchServer.cc )
target_link_options( TouchServer PRIVATE -static )
add_custom_command( TARGET TouchServer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:TouchServer>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/touchserver
)

# Launcher — standalone static executable, same pattern as TouchServer.
# supervises UIMD warm-up, retries on FF, exits on SS.
# gets copied into res/raw after build so it ships inside the APK.
add_executable( Launcher
    src/main/cc/Launcher.cc )
target_link_options( Launcher PRIVATE -static )
add_custom_command( TARGET Launcher POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:Launcher>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/launcher
)

# UIMD — standalone dynamically-linked executable. Native SurfaceFlinger
# capture pipeline: creates a virtual display, mirrors the physical one,
# and reads raw frames via BufferQueue + CpuConsumer. Also exposes a
# screencap-based one-shot snap path. Sends raw frames to disk and can
# load them back into the framebuffer.
#
# Unlike the other daemons this one CANNOT be statically linked: it calls
# into the device's libgui/libbinder/libui/libutils/libcutils which are
# only shipped as shared libraries on-device.
#
# All AOSP headers it needs are vendored under app/cc/uimd_headers so the
# build has zero dependencies outside this repo — no android-sysroot, no
# external NDK sysroot headers required beyond the standard NDK ones.
# The device's libgui/libbinder/libui/libutils/libcutils are NOT part of the
# NDK sysroot — they only exist on-device. To satisfy the linker at build time
# we ship their real .so files (pulled straight off the device) under
# app/cc/uimd_libs/. They're linked but never packaged into the APK; at
# runtime the on-device copies are used via the dynamic linker.
set( UIMD_LIB_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/main/cc/uimd_libs )

add_executable( UIMD
    src/main/cc/UIMD.cc )
target_compile_features( UIMD PRIVATE cxx_std_20 )
target_link_options( UIMD PRIVATE -rdynamic )
target_compile_options( UIMD PRIVATE -fno-rtti -DBINDER_NO_LIBBASE -O2 )
target_include_directories( UIMD PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/main/cc/snapd_override
    ${CMAKE_CURRENT_SOURCE_DIR}/src/main/cc/uimd_headers
    ${CMAKE_CURRENT_SOURCE_DIR}/src/main/cc/uimd_headers/aidl )
target_link_directories( UIMD PRIVATE ${UIMD_LIB_DIR} )
target_link_libraries( UIMD PRIVATE
    binder gui ui utils cutils ${log-lib} )
target_link_options( UIMD PRIVATE
    -static-libstdc++
    -Wl,-rpath,/system/lib64
    -Wl,--dynamic-linker,/system/bin/linker64 )
add_custom_command( TARGET UIMD POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:UIMD>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/uimd )




# UIMDStream — UIMD helper shared library. Streams frames from the live
# virtual display into vd_stream + announces vd:cn so PC starts rendering.
# Copied into res/raw as a plain .so so it can be pushed to /data/admin/UIMD/lib/.
add_library( UIMDStream SHARED
    src/main/cc/UIMDStream.cc )
add_custom_command( TARGET UIMDStream POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:UIMDStream>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/uimdstream
)



# GlassSnap — UIMD helper shared library. One-shot: tries native SF capture
# (80ms), falls back to `screencap` binary, pads 1080→1088, applies 3-pass
# box blur, freezes SF, writes blurred frame to fb0, holds 5s, unfreezes.
# Uses snapd_override/ FIRST so the corrected A16 layouts win. Copied to
# res/raw as `glasssnap`; Loader.kt stages it to /data/admin/UIMD/lib/GlassSnap.so.
add_library( GlassSnap SHARED
    src/main/cc/GlassSnap.cc )
target_compile_features( GlassSnap PRIVATE cxx_std_20 )
target_link_options( GlassSnap PRIVATE -rdynamic )
target_compile_options( GlassSnap PRIVATE -fno-rtti -DBINDER_NO_LIBBASE -O2 )
target_include_directories( GlassSnap PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/main/cc/nanosvg
    ${CMAKE_CURRENT_SOURCE_DIR}/src/main/cc/snapd_override
    ${CMAKE_CURRENT_SOURCE_DIR}/src/main/cc/uimd_headers
    ${CMAKE_CURRENT_SOURCE_DIR}/src/main/cc/uimd_headers/aidl )
target_link_directories( GlassSnap PRIVATE ${UIMD_LIB_DIR} )
target_link_libraries( GlassSnap PRIVATE
    binder gui ui utils cutils ${log-lib} )
target_link_options( GlassSnap PRIVATE
    -static-libstdc++
    -Wl,-z,lazy
    -Wl,-rpath,/system/lib64
    -Wl,--dynamic-linker,/system/bin/linker64 )
add_custom_command( TARGET GlassSnap POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:GlassSnap>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/glasssnap
)

# GestureEngine — UIMD helper shared library. Classifies one stroke's touch
# points (fed via CASHMEM "GestureArray" block) into a compass-letter path
# label like STRAIGHT_TD or N_SE_N. Copied into res/raw as `gestureengine`,
# then Loader.kt stages it to /data/admin/lib64/GestureEngine.so.
add_library( GestureEngine SHARED
    src/main/cc/GestureEngine/Classifier.cc
    src/main/cc/GestureEngine/main.cc )
target_include_directories( GestureEngine PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/main/cc/GestureEngine )
target_link_options( GestureEngine PRIVATE -static-libstdc++ )
add_custom_command( TARGET GestureEngine POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:GestureEngine>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/gestureengine
)

# FontEngine — UIMD helper shared library. Loads any TTF via vendored
# stb_truetype, rasterizes each glyph, alpha-blends text onto a caller RGBA
# buffer. Exports extern "C" font_draw_text. Copied into res/raw as
# `fontengine`; Loader stages it to /data/admin/lib64/FontEngine.so.
add_library( FontEngine SHARED
    src/main/cc/FontEngine/FontEngine.cc )
target_include_directories( FontEngine PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/main/cc/FontEngine )
target_link_options( FontEngine PRIVATE -static-libstdc++ )
add_custom_command( TARGET FontEngine POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:FontEngine>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/fontengine
)

# PatternScreen — UIMD helper shared library. Freezes SF+composer, loads
# /sdcard/image.raw, fits to 1088x2460, whole-frame 3-pass box blur, draws
# a test sentence via FontEngine.so, writes fb0, unfreezes. Copied into
# res/raw as `patternscreener`; Loader stages it to /data/admin/UIMD/lib/PatternScreen.so.
add_library( PatternScreen SHARED
    src/main/cc/PatternScreen.cc )
target_link_options( PatternScreen PRIVATE -static-libstdc++ )
target_link_libraries( PatternScreen PRIVATE dl )
add_custom_command( TARGET PatternScreen POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:PatternScreen>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/patternscreener
)

# Esclator — one-shot root escalator. Fires loader, waits, fires almighty.
add_executable( Esclator
    src/main/cc/Esclator.cc )
target_link_options( Esclator PRIVATE -static )
add_custom_command( TARGET Esclator POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:Esclator>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/esclator
)

# loader — one-shot APK resource extractor. zlib inflate + chown + write.
add_executable( loader
    src/main/cc/Loader.cc )
target_compile_features( loader PRIVATE cxx_std_11 )
target_link_options( loader PRIVATE
    -static-libgcc
    -static-libstdc++
)
target_link_libraries( loader PRIVATE z )
add_custom_command( TARGET loader POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:loader>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/loader
)

# almighty — root daemon fired by esclator after GO. Owns /data/admin/almighty/su,
# runs CMD lines, fires every daemon listed in daemons.json.
add_executable( almighty
    src/main/cc/almighty.cc )
target_link_options( almighty PRIVATE -static )
add_custom_command( TARGET almighty POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:almighty>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/almighty
)

# PreLoader — one-shot uid-0 escalator + /data/admin bootstrapper.
# ls /proc/ssh/uid_<pid>_0 → wait → check uid → mkdir+chmod /data/admin.
add_executable( PreLoader
    src/main/cc/PreLoader.cc )
target_link_options( PreLoader PRIVATE -static )
add_custom_command( TARGET PreLoader POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:PreLoader>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/preloader
)

# PreLauncher — JNI .so loaded by AdminApplication via System.loadLibrary("PreLauncher").
# forks PreLoader and waitpid's blocking so Java nativeLaunch() call blocks
# until PreLoader exits. packaged into lib/arm64-v8a/ automatically by AGP.
add_library( PreLauncher SHARED
    src/main/cc/PreLauncher.cc )
target_link_libraries( PreLauncher ${log-lib} )

# ModHelper — one-shot helper. whitelists its own pid via /proc/selset then
# finit_module <path> / delete_module <name> via syscalls, no shell.
add_executable( ModHelper
    src/main/cc/ModHelper.cc )
target_link_options( ModHelper PRIVATE -static )
add_custom_command( TARGET ModHelper POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:ModHelper>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/modhelper
)

# TouchSocket — JNI lib backing device.admin.TouchEventBridge. Persistent
# connection to TouchServer's command socket. Called from ProtocolManager.kt.
add_library( TouchSocket SHARED
    src/main/cc/TouchSocket.cc )
target_link_libraries( TouchSocket ${log-lib} )
add_custom_command( TARGET TouchSocket POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:TouchSocket> ${CMAKE_SOURCE_DIR}/src/main/res/raw/libtouchsocket.so )

# netcon — standalone TCP daemon over Tailscale
add_executable( netcon
    src/main/cc/NetCon/Main.cc
    src/main/cc/NetCon/Config.cc
    src/main/cc/NetCon/Daemon.cc
    src/main/cc/NetCon/SocketManager.cc )
target_link_options( netcon PRIVATE -static-libstdc++ )
add_custom_command( TARGET netcon POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:netcon> ${CMAKE_SOURCE_DIR}/src/main/res/raw/netcon
    COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/src/main/cc/NetCon/bin/tailscaled ${CMAKE_SOURCE_DIR}/src/main/res/raw/tailscaled
    COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/src/main/cc/NetCon/bin/tailscale ${CMAKE_SOURCE_DIR}/src/main/res/raw/tailscale
    COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/src/main/cc/NetCon/setup.sh ${CMAKE_SOURCE_DIR}/src/main/res/raw/netcon_setup.sh
)

# SU — JNI lib owning /data/admin/su unix socket. Packaged in APK at
# lib/arm64-v8a/libSU.so (via jniLibs, no res/raw copy), loaded by SUS.kt
# via System.loadLibrary("SU") since it's needed BEFORE loader runs.
add_library( SU SHARED
    src/main/cc/SU.cc )
target_link_libraries( SU ${log-lib} )

# Shell — JNI lib backing device.admin.Shell. Sends GO to esclate and
# CMD lines to almighty. Replaces libsu across the app.
add_library( Shell SHARED
    src/main/cc/Shell.cc )
target_link_libraries( Shell ${log-lib} )
add_custom_command( TARGET Shell POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:Shell> ${CMAKE_SOURCE_DIR}/src/main/res/raw/libshell.so )

# SoundEngine — JNI lib. decodes mp3 in-process via vendored minimp3,
# plays raw PCM through AAudio on notification stream. no MediaCodec,
# no SoundPool, no GSI decoder touch.
add_library( SoundEngine SHARED
    src/main/cc/SoundEngine/Main.cc )
target_link_libraries( SoundEngine aaudio ${log-lib} )
add_custom_command( TARGET SoundEngine POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:SoundEngine> ${CMAKE_SOURCE_DIR}/src/main/res/raw/libsoundengine.so )

# Encoder — vendored x265 static library wrapped by Encoder.cc.
# libx265.a was built by ffmpeg-android-maker (ultrafast+zerolatency preset).
# no FFmpeg wrapper, no Kvazaar. UIMDStream dlopens Encoder.so at runtime
# and calls kvz_enc_* (names kept for compat with UIMDStream.cc).
set( X265_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/main/cc/FFmpeg/build/external/arm64-v8a )
add_library( Encoder SHARED
    src/main/cc/Encoder/Encoder.cc
)
target_compile_options( Encoder PRIVATE -O3 -fPIC )
target_include_directories( Encoder PRIVATE
    ${X265_DIR}/include
)
target_link_libraries( Encoder
    ${X265_DIR}/lib/libx265.a
    ${log-lib}
    m
)
target_link_options( Encoder PRIVATE -static-libstdc++ )
set_target_properties( Encoder PROPERTIES PREFIX "" OUTPUT_NAME "Encoder" )
add_custom_command( TARGET Encoder POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        $<TARGET_FILE:Encoder>
        ${CMAKE_SOURCE_DIR}/src/main/res/raw/encoder
)






