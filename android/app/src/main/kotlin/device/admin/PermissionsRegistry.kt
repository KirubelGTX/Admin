// Comprehensive Android permissions catalog for the admin app. Enumerates
// every permission declared in the manifest grouped by category (NORMAL,
// DANGEROUS, SPECIAL, HEALTH) and checks their current grant status using
// ContextCompat, AppOpsManager, Settings.Secure, and PackageManager. Exposes
// getAll() for the Flutter permissions UI and toMapList() for MethodChannel
// serialization back to Dart.
package device.admin

import android.app.AppOpsManager
import android.app.NotificationManager
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build
import android.os.Environment
import android.provider.Settings
import android.content.Intent
import android.net.Uri
import androidx.core.content.ContextCompat

// enum:PermCategory — classifies each permission as NORMAL, DANGEROUS, SPECIAL, or HEALTH for UI filtering.
enum class PermCategory { NORMAL, DANGEROUS, SPECIAL, HEALTH }

// data class:PermInfo — holds a single permission's full name, short name, category, minimum API level, current grant status, and human-readable description.
data class PermInfo(
    val name: String,
    val shortName: String,
    val category: PermCategory,
    val minApi: Int,
    val granted: Boolean,
    val description: String
)

// object:PermissionsRegistry — singleton that builds the full permission list and provides serialization to Flutter. calls: ContextCompat.checkSelfPermission, AppOpsManager.unsafeCheckOpNoThrow, Settings.canDrawOverlays, Settings.System.canWrite, Environment.isExternalStorageManager, NotificationManager.isNotificationPolicyAccessGranted, PackageManager.checkPermission, Settings.Secure.getString.
object PermissionsRegistry {

    // function:getAll — builds and returns the complete list of all tracked permissions with their current grant status. calls: normal, dangerous, special, rootSpecial, bindCheck, health helper functions.
    fun getAll(context: Context): List<PermInfo> = buildList {

        // ── NORMAL ──
        // function:normal — adds a NORMAL permission entry to the list if the device API level meets the minimum. calls: ContextCompat.checkSelfPermission.
        normal(context, "android.permission.INTERNET", "Unrestricted internet access", 1)
        normal(context, "android.permission.ACCESS_NETWORK_STATE", "Read network state", 1)
        normal(context, "android.permission.ACCESS_WIFI_STATE", "Read WiFi state", 1)
        normal(context, "android.permission.CHANGE_NETWORK_STATE", "Change network connectivity", 1)
        normal(context, "android.permission.CHANGE_WIFI_STATE", "Change WiFi settings", 1)
        normal(context, "android.permission.CHANGE_WIFI_MULTICAST_STATE", "Change WiFi multicast", 1)
        normal(context, "android.permission.BLUETOOTH", "Use Bluetooth (legacy)", 1)
        normal(context, "android.permission.BLUETOOTH_ADMIN", "Admin Bluetooth (legacy)", 1)
        normal(context, "android.permission.BROADCAST_STICKY", "Send sticky broadcasts", 1)
        normal(context, "android.permission.DISABLE_KEYGUARD", "Temporarily disable keyguard", 1)
        normal(context, "android.permission.EXPAND_STATUS_BAR", "Expand/collapse status bar", 1)
        normal(context, "android.permission.FLASHLIGHT", "Use flashlight LED", 1)
        normal(context, "android.permission.GET_PACKAGE_SIZE", "Read app storage size", 1)
        normal(context, "android.permission.INSTALL_SHORTCUT", "Add home screen shortcut", 1)
        normal(context, "android.permission.UNINSTALL_SHORTCUT", "Remove home screen shortcut", 1)
        normal(context, "android.permission.KILL_BACKGROUND_PROCESSES", "Kill background apps", 1)
        normal(context, "android.permission.MANAGE_OWN_CALLS", "Manage own phone calls", 26)
        normal(context, "android.permission.MODIFY_AUDIO_SETTINGS", "Change audio/sound settings", 1)
        normal(context, "android.permission.NFC", "Use NFC hardware", 9)
        normal(context, "android.permission.NFC_TRANSACTION_EVENT", "Receive NFC transaction events", 28)
        normal(context, "android.permission.READ_SYNC_SETTINGS", "Read account sync settings", 1)
        normal(context, "android.permission.READ_SYNC_STATS", "Read sync statistics", 1)
        normal(context, "android.permission.RECEIVE_BOOT_COMPLETED", "Auto-start on device boot", 1)
        normal(context, "android.permission.REORDER_TASKS", "Reorder tasks in recents", 1)
        normal(context, "android.permission.REQUEST_COMPANION_RUN_IN_BACKGROUND", "Companion app background run", 26)
        normal(context, "android.permission.REQUEST_COMPANION_USE_DATA_IN_BACKGROUND", "Companion app background data", 26)
        normal(context, "android.permission.REQUEST_DELETE_PACKAGES", "Request app uninstall dialog", 28)
        normal(context, "android.permission.REQUEST_IGNORE_BATTERY_OPTIMIZATIONS", "Ignore battery optimizations", 23)
        normal(context, "android.permission.REQUEST_INSTALL_PACKAGES", "Trigger app install dialog", 23)
        normal(context, "android.permission.SCHEDULE_EXACT_ALARM", "Schedule exact alarms", 31)
        normal(context, "android.permission.USE_EXACT_ALARM", "Use exact alarm API", 33)
        normal(context, "android.permission.SET_ALARM", "Set alarms in clock apps", 1)
        normal(context, "android.permission.SET_WALLPAPER", "Set device wallpaper", 1)
        normal(context, "android.permission.SET_WALLPAPER_HINTS", "Set wallpaper crop hints", 1)
        normal(context, "android.permission.TRANSMIT_IR", "Use infrared blaster", 19)
        normal(context, "android.permission.USE_BIOMETRIC", "Use biometric authentication", 28)
        normal(context, "android.permission.USE_FINGERPRINT", "Use fingerprint (legacy)", 23)
        normal(context, "android.permission.USE_FULL_SCREEN_INTENT", "Full-screen notification intents", 29)
        normal(context, "android.permission.VIBRATE", "Vibrate the device", 1)
        normal(context, "android.permission.WAKE_LOCK", "Keep CPU awake", 1)
        normal(context, "android.permission.WRITE_SYNC_SETTINGS", "Write account sync settings", 1)
        normal(context, "android.permission.FOREGROUND_SERVICE", "Run foreground services", 28)
        normal(context, "android.permission.FOREGROUND_SERVICE_CAMERA", "Foreground service: camera type", 34)
        normal(context, "android.permission.FOREGROUND_SERVICE_CONNECTED_DEVICE", "Foreground service: connected device type", 34)
        normal(context, "android.permission.FOREGROUND_SERVICE_DATA_SYNC", "Foreground service: data sync type", 34)
        normal(context, "android.permission.FOREGROUND_SERVICE_HEALTH", "Foreground service: health type", 34)
        normal(context, "android.permission.FOREGROUND_SERVICE_LOCATION", "Foreground service: location type", 34)
        normal(context, "android.permission.FOREGROUND_SERVICE_MEDIA_PLAYBACK", "Foreground service: media playback type", 34)
        normal(context, "android.permission.FOREGROUND_SERVICE_MEDIA_PROJECTION", "Foreground service: media projection type", 34)
        normal(context, "android.permission.FOREGROUND_SERVICE_MICROPHONE", "Foreground service: microphone type", 34)
        normal(context, "android.permission.FOREGROUND_SERVICE_PHONE_CALL", "Foreground service: phone call type", 34)
        normal(context, "android.permission.FOREGROUND_SERVICE_REMOTE_MESSAGING", "Foreground service: remote messaging type", 34)
        normal(context, "android.permission.FOREGROUND_SERVICE_SPECIAL_USE", "Foreground service: special use type", 34)
        normal(context, "android.permission.FOREGROUND_SERVICE_SYSTEM_EXEMPTED", "Foreground service: system exempted type", 34)
        normal(context, "android.permission.HIDE_OVERLAY_WINDOWS", "Hide other apps overlay windows", 31)
        normal(context, "android.permission.HIGH_SAMPLING_RATE_SENSORS", "Sensor data at >200Hz", 31)
        normal(context, "android.permission.MANAGE_MEDIA", "Manage media files via MediaStore", 31)
        normal(context, "android.permission.QUERY_ALL_PACKAGES", "See all installed packages", 30)
        normal(context, "android.permission.UPDATE_PACKAGES_WITHOUT_USER_ACTION", "Silent OTA-style updates", 31)

        // ── DANGEROUS ──
        // function:dangerous — adds a DANGEROUS permission entry to the list if the device API level meets the minimum. calls: ContextCompat.checkSelfPermission.
        dangerous(context, "android.permission.ACCEPT_HANDOVER", "Accept ongoing call from another app", 28)
        dangerous(context, "android.permission.ACCESS_BACKGROUND_LOCATION", "Location access while in background", 29)
        dangerous(context, "android.permission.ACCESS_COARSE_LOCATION", "Network-based coarse location", 1)
        dangerous(context, "android.permission.ACCESS_FINE_LOCATION", "GPS precise location", 1)
        dangerous(context, "android.permission.ACCESS_MEDIA_LOCATION", "GPS in media file metadata", 29)
        dangerous(context, "android.permission.ACTIVITY_RECOGNITION", "Detect walking/running/cycling", 29)
        dangerous(context, "android.permission.ADD_VOICEMAIL", "Add voicemail messages", 14)
        dangerous(context, "android.permission.ANSWER_PHONE_CALLS", "Answer/decline calls programmatically", 26)
        dangerous(context, "android.permission.BLUETOOTH_ADVERTISE", "Advertise via Bluetooth LE", 31)
        dangerous(context, "android.permission.BLUETOOTH_CONNECT", "Connect to paired BT devices", 31)
        dangerous(context, "android.permission.BLUETOOTH_SCAN", "Scan for nearby BT devices", 31)
        dangerous(context, "android.permission.BODY_SENSORS", "Read body sensors (heart rate etc.)", 20)
        dangerous(context, "android.permission.BODY_SENSORS_BACKGROUND", "Read body sensors in background", 33)
        dangerous(context, "android.permission.CALL_PHONE", "Make phone calls directly", 1)
        dangerous(context, "android.permission.CAMERA", "Access camera hardware", 1)
        dangerous(context, "android.permission.GET_ACCOUNTS", "Read accounts on device", 1)
        dangerous(context, "android.permission.NEARBY_WIFI_DEVICES", "Discover local WiFi devices", 33)
        dangerous(context, "android.permission.POST_NOTIFICATIONS", "Post status bar notifications", 33)
        dangerous(context, "android.permission.PROCESS_OUTGOING_CALLS", "Read/redirect outgoing calls", 1)
        dangerous(context, "android.permission.READ_CALL_LOG", "Read call history", 16)
        dangerous(context, "android.permission.READ_CALENDAR", "Read calendar events", 1)
        dangerous(context, "android.permission.READ_CONTACTS", "Read contacts list", 1)
        dangerous(context, "android.permission.READ_EXTERNAL_STORAGE", "Read files (legacy pre-API33)", 1)
        dangerous(context, "android.permission.READ_MEDIA_AUDIO", "Read audio files", 33)
        dangerous(context, "android.permission.READ_MEDIA_IMAGES", "Read image files", 33)
        dangerous(context, "android.permission.READ_MEDIA_VIDEO", "Read video files", 33)
        dangerous(context, "android.permission.READ_MEDIA_VISUAL_USER_SELECTED", "User-selected photo/video access", 34)
        dangerous(context, "android.permission.READ_PHONE_NUMBERS", "Read phone numbers on SIM", 26)
        dangerous(context, "android.permission.READ_PHONE_STATE", "Read phone identity/state", 1)
        dangerous(context, "android.permission.READ_SMS", "Read SMS messages", 1)
        dangerous(context, "android.permission.RECEIVE_MMS", "Receive MMS messages", 1)
        dangerous(context, "android.permission.RECEIVE_SMS", "Receive SMS messages", 1)
        dangerous(context, "android.permission.RECEIVE_WAP_PUSH", "Receive WAP push notifications", 1)
        dangerous(context, "android.permission.RECORD_AUDIO", "Use microphone to record audio", 1)
        dangerous(context, "android.permission.SEND_SMS", "Send SMS messages", 1)
        dangerous(context, "android.permission.USE_SIP", "Use SIP/VoIP calls", 9)
        dangerous(context, "android.permission.UWB_RANGING", "Ultra-wideband distance ranging", 31)
        dangerous(context, "android.permission.WRITE_CALENDAR", "Create/edit calendar events", 1)
        dangerous(context, "android.permission.WRITE_CALL_LOG", "Write call history", 16)
        dangerous(context, "android.permission.WRITE_CONTACTS", "Create/edit contacts", 1)
        dangerous(context, "android.permission.WRITE_EXTERNAL_STORAGE", "Write files (legacy pre-API29)", 1)

        // ── SPECIAL ──
        // function:special — adds a SPECIAL permission with a custom grant-check lambda (overlay, settings, storage, DND, usage stats). calls: Settings.canDrawOverlays, Settings.System.canWrite, Environment.isExternalStorageManager, NotificationManager.isNotificationPolicyAccessGranted, AppOpsManager.unsafeCheckOpNoThrow.
        special(context, "android.permission.SYSTEM_ALERT_WINDOW", "Draw over other apps", 1) { Settings.canDrawOverlays(context) }
        special(context, "android.permission.WRITE_SETTINGS", "Write system settings", 1) { Settings.System.canWrite(context) }
        special(context, "android.permission.MANAGE_EXTERNAL_STORAGE", "Manage ALL files (Files app level)", 30) {
            if (Build.VERSION.SDK_INT >= 30) Environment.isExternalStorageManager() else false
        }
        special(context, "android.permission.ACCESS_NOTIFICATION_POLICY", "Access Do Not Disturb settings", 23) {
            (context.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager).isNotificationPolicyAccessGranted
        }
        special(context, "android.permission.PACKAGE_USAGE_STATS", "Read per-app usage statistics", 21) {
            val ops = context.getSystemService(Context.APP_OPS_SERVICE) as AppOpsManager
            ops.unsafeCheckOpNoThrow(AppOpsManager.OPSTR_GET_USAGE_STATS, android.os.Process.myUid(), context.packageName) == AppOpsManager.MODE_ALLOWED
        }
        special(context, "android.permission.BIND_NOTIFICATION_LISTENER_SERVICE", "Read all notifications", 18) {
            val listeners = Settings.Secure.getString(context.contentResolver, "enabled_notification_listeners") ?: ""
            listeners.contains(context.packageName)
        }

        // ── ROOT SPECIALS ──
        // function:rootSpecial — adds a root-granted permission checked via PackageManager.checkPermission (works after pm grant). calls: context.packageManager.checkPermission.
        rootSpecial(context, "android.permission.WRITE_SECURE_SETTINGS", "Write secure system settings", 3)
        rootSpecial(context, "android.permission.READ_LOGS", "Read system logcat", 1)
        rootSpecial(context, "android.permission.DUMP", "Dump system service state", 1)
        rootSpecial(context, "android.permission.INSTALL_PACKAGES", "Install APKs silently", 1)
        rootSpecial(context, "android.permission.DELETE_PACKAGES", "Uninstall apps silently", 1)
        rootSpecial(context, "android.permission.REBOOT", "Reboot the device", 1)
        rootSpecial(context, "android.permission.SET_TIME", "Set system clock", 1)
        rootSpecial(context, "android.permission.SET_TIME_ZONE", "Set system timezone", 1)
        rootSpecial(context, "android.permission.MODIFY_PHONE_STATE", "Modify radio/phone state", 1)
        rootSpecial(context, "android.permission.STATUS_BAR", "Expand/collapse status bar programmatically", 1)
        rootSpecial(context, "android.permission.STOP_APP_SWITCHES", "Block task switching", 1)
        rootSpecial(context, "android.permission.CAPTURE_AUDIO_OUTPUT", "Capture system audio output", 19)
        rootSpecial(context, "android.permission.CAPTURE_VIDEO_OUTPUT", "Capture screen as video", 19)
        rootSpecial(context, "android.permission.CHANGE_BACKGROUND_DATA_SETTING", "Toggle background data globally", 3)
        rootSpecial(context, "android.permission.MANAGE_DEVICE_ADMINS", "Manage device admin apps", 8)
        rootSpecial(context, "android.permission.MEDIA_CONTENT_CONTROL", "Control media playback globally", 19)
        rootSpecial(context, "android.permission.MOUNT_FORMAT_FILESYSTEMS", "Format external storage", 1)
        rootSpecial(context, "android.permission.MOUNT_UNMOUNT_FILESYSTEMS", "Mount/unmount storage", 1)
        rootSpecial(context, "android.permission.READ_PRIVILEGED_PHONE_STATE", "Read privileged phone identity", 26)
        rootSpecial(context, "android.permission.WRITE_APN_SETTINGS", "Write carrier APN config", 1)
        rootSpecial(context, "android.permission.BATTERY_STATS", "Read detailed battery history", 1)
        rootSpecial(context, "android.permission.GET_TASKS", "Read running tasks (privileged)", 1)
        rootSpecial(context, "android.permission.SET_PREFERRED_APPLICATIONS", "Set default apps programmatically", 1)
        rootSpecial(context, "android.permission.BROADCAST_SMS", "Broadcast SMS receive events", 2)
        rootSpecial(context, "android.permission.BROADCAST_WAP_PUSH", "Broadcast WAP push events", 2)
        rootSpecial(context, "android.permission.CHANGE_COMPONENT_ENABLED_STATE", "Enable/disable app components", 1)
        rootSpecial(context, "android.permission.CLEAR_APP_CACHE", "Clear any app's cache", 1)
        rootSpecial(context, "android.permission.CONTROL_LOCATION_UPDATES", "Toggle carrier location updates", 1)
        rootSpecial(context, "android.permission.FORCE_STOP_PACKAGES", "Force-stop any app", 1)
        rootSpecial(context, "android.permission.REMOTE_AUDIO_PLAYBACK", "Remote audio playback control", 19)
        rootSpecial(context, "android.permission.SET_ANIMATION_SCALE", "Change system animation speed", 1)
        rootSpecial(context, "android.permission.SET_DEBUG_APP", "Set app as debug target", 1)
        rootSpecial(context, "android.permission.SET_PROCESS_LIMIT", "Limit max background processes", 1)
        rootSpecial(context, "android.permission.SIGNAL_PERSISTENT_PROCESSES", "Signal system processes", 1)
        rootSpecial(context, "android.permission.UPDATE_DEVICE_STATS", "Update system device stats", 1)
        rootSpecial(context, "android.permission.MASTER_CLEAR", "Factory reset the device", 1)
        rootSpecial(context, "android.permission.INTERACT_ACROSS_USERS", "Interact across user profiles", 17)
        rootSpecial(context, "android.permission.INTERACT_ACROSS_USERS_FULL", "Full cross-user access", 17)
        rootSpecial(context, "android.permission.MANAGE_USERS", "Create/delete user accounts", 17)
        rootSpecial(context, "android.permission.MANAGE_PROFILE_AND_DEVICE_OWNERS", "Manage profile/device owner apps", 24)
        rootSpecial(context, "android.permission.NETWORK_STACK", "Full network stack control", 29)
        rootSpecial(context, "android.permission.OBSERVE_GRANT_REVOKE_PERMISSIONS", "Monitor all permission changes", 30)
        rootSpecial(context, "android.permission.OVERRIDE_WIFI_CONFIG", "Override WiFi configuration", 1)
        rootSpecial(context, "android.permission.MANAGE_WIFI_MULTICAST", "Manage WiFi multicast state", 9)

        // ── HEALTH ──
        // function:health — adds a HEALTH permission entry checked via ContextCompat.checkSelfPermission. calls: ContextCompat.checkSelfPermission.
        health(context, "android.permission.health.READ_HEART_RATE", "Read heart rate sensor", 36)
        health(context, "android.permission.health.READ_OXYGEN_SATURATION", "Read blood oxygen (SpO2)", 36)
        health(context, "android.permission.health.READ_SKIN_TEMPERATURE", "Read skin temperature", 36)
        health(context, "android.permission.health.READ_STEPS", "Read step count", 36)
        health(context, "android.permission.health.READ_CALORIES_BURNED", "Read calories burned", 36)
        health(context, "android.permission.health.READ_DISTANCE", "Read distance traveled", 36)
        health(context, "android.permission.health.READ_ELEVATION_GAINED", "Read elevation gained", 36)
        health(context, "android.permission.health.READ_EXERCISE_ROUTE", "Read GPS exercise routes", 36)
        health(context, "android.permission.health.READ_FLOORS_CLIMBED", "Read floors climbed", 36)
        health(context, "android.permission.health.READ_HYDRATION", "Read hydration/water intake", 36)
        health(context, "android.permission.health.READ_NUTRITION", "Read nutrition/food logs", 36)
        health(context, "android.permission.health.READ_POWER", "Read power output data", 36)
        health(context, "android.permission.health.READ_RESPIRATORY_RATE", "Read breathing rate", 36)
        health(context, "android.permission.health.READ_RESTING_HEART_RATE", "Read resting heart rate", 36)
        health(context, "android.permission.health.READ_SLEEP", "Read sleep tracking data", 36)
        health(context, "android.permission.health.READ_SPEED", "Read speed/pace data", 36)
        health(context, "android.permission.health.READ_TOTAL_CALORIES_BURNED", "Read total daily calories", 36)
        health(context, "android.permission.health.READ_VO2_MAX", "Read VO2 max fitness level", 36)
        health(context, "android.permission.health.READ_WEIGHT", "Read body weight data", 36)
        health(context, "android.permission.health.READ_WHEELCHAIR_PUSHES", "Read wheelchair push count", 36)
        health(context, "android.permission.health.READ_MENSTRUATION", "Read menstruation cycle data", 36)
        health(context, "android.permission.health.READ_INTERMENSTRUAL_BLEEDING", "Read spotting data", 36)
        health(context, "android.permission.health.READ_OVULATION_TEST", "Read ovulation test results", 36)
        health(context, "android.permission.health.READ_SEXUAL_ACTIVITY", "Read sexual activity logs", 36)
        health(context, "android.permission.health.WRITE_HEART_RATE", "Write heart rate data", 36)
        health(context, "android.permission.health.WRITE_STEPS", "Write step count data", 36)
        health(context, "android.permission.health.WRITE_SLEEP", "Write sleep data", 36)
        health(context, "android.permission.health.WRITE_WEIGHT", "Write body weight", 36)
        health(context, "android.permission.health.WRITE_NUTRITION", "Write nutrition/food data", 36)
        health(context, "android.permission.health.WRITE_EXERCISE_ROUTE", "Write GPS exercise route", 36)

        // ── BINDING ──
        // function:bindCheck — checks if a BIND_ permission is enabled by looking for the app's package name in the given Settings.Secure key. calls: Settings.Secure.getString.
        bindCheck(context, "android.permission.BIND_NOTIFICATION_LISTENER_SERVICE", "Read all notifications", 18, "enabled_notification_listeners")
        rootSpecial(context, "android.permission.BIND_INPUT_METHOD", "Bind as input method (keyboard)", 3)
        rootSpecial(context, "android.permission.BIND_AUTOFILL_SERVICE", "Bind as autofill provider", 26)
        rootSpecial(context, "android.permission.BIND_VR_LISTENER_SERVICE", "Bind as VR listener", 24)
        rootSpecial(context, "android.permission.BIND_DREAM_SERVICE", "Bind as screensaver/daydream", 18)
        rootSpecial(context, "android.permission.BIND_PRINT_SERVICE", "Bind as print service", 19)
        rootSpecial(context, "android.permission.BIND_QUICK_SETTINGS_TILE", "Bind as QS tile", 24)
        rootSpecial(context, "android.permission.BIND_WALLPAPER", "Bind as live wallpaper", 8)
        rootSpecial(context, "android.permission.BIND_VOICE_INTERACTION", "Bind as voice assistant", 21)
        rootSpecial(context, "android.permission.BIND_INCALL_SERVICE", "Bind as in-call UI", 23)
        rootSpecial(context, "android.permission.BIND_TELECOM_CONNECTION_SERVICE", "Bind as telecom connection", 23)
        rootSpecial(context, "android.permission.BIND_COMPANION_DEVICE_SERVICE", "Bind as companion device", 33)
        rootSpecial(context, "android.permission.BIND_NFC_SERVICE", "Bind as NFC card emulation", 19)
        rootSpecial(context, "android.permission.BIND_CONTROLS", "Bind as device controls provider", 30)
        rootSpecial(context, "android.permission.HIDE_OVERLAY_WINDOWS", "Hide other apps overlays", 31)
        rootSpecial(context, "android.permission.DETECT_SCREEN_CAPTURE", "Detect when screen is captured", 34)
        rootSpecial(context, "android.permission.READ_BASIC_PHONE_STATE", "Read basic phone state (no popup)", 33)
        rootSpecial(context, "android.permission.MANAGE_ACCOUNTS", "Manage accounts on device", 5)
        rootSpecial(context, "android.permission.USE_CREDENTIALS", "Use account credentials", 5)
        rootSpecial(context, "android.permission.STOP_APP_SWITCHES", "Block task switching system-wide", 1)
        rootSpecial(context, "android.permission.CONTROL_KEYGUARD", "Control the lock screen", 1)
    }

    // ── Internal helpers ──

    // function:normal — adds a NORMAL PermInfo entry to the list after checking self-permission grant status. calls: ContextCompat.checkSelfPermission.
    private fun MutableList<PermInfo>.normal(ctx: Context, name: String, desc: String, api: Int) {
        if (Build.VERSION.SDK_INT < api) return
        val ok = ContextCompat.checkSelfPermission(ctx, name) == PackageManager.PERMISSION_GRANTED
        add(PermInfo(name, name.substringAfterLast('.'), PermCategory.NORMAL, api, ok, desc))
    }

    // function:dangerous — adds a DANGEROUS PermInfo entry to the list after checking self-permission grant status. calls: ContextCompat.checkSelfPermission.
    private fun MutableList<PermInfo>.dangerous(ctx: Context, name: String, desc: String, api: Int) {
        if (Build.VERSION.SDK_INT < api) return
        val ok = ContextCompat.checkSelfPermission(ctx, name) == PackageManager.PERMISSION_GRANTED
        add(PermInfo(name, name.substringAfterLast('.'), PermCategory.DANGEROUS, api, ok, desc))
    }

    // function:special — adds a SPECIAL PermInfo entry with a custom lambda to determine grant status. calls: check lambda provided by caller.
    private fun MutableList<PermInfo>.special(
        ctx: Context, name: String, desc: String, api: Int, check: () -> Boolean
    ) {
        if (Build.VERSION.SDK_INT < api) return
        add(PermInfo(name, name.substringAfterLast('.'), PermCategory.SPECIAL, api,
            runCatching { check() }.getOrDefault(false), desc))
    }

    // function:rootSpecial — adds a root-granted permission entry checked via PackageManager.checkPermission. calls: ctx.packageManager.checkPermission.
    private fun MutableList<PermInfo>.rootSpecial(ctx: Context, name: String, desc: String, api: Int) {
        if (Build.VERSION.SDK_INT < api) return
        val ok = ctx.packageManager.checkPermission(name, ctx.packageName) == PackageManager.PERMISSION_GRANTED
        add(PermInfo(name, name.substringAfterLast('.'), PermCategory.SPECIAL, api, ok, desc))
    }

    // function:bindCheck — checks if a BIND_ permission is enabled by looking for the app's package name in a Settings.Secure key. calls: Settings.Secure.getString.
    private fun MutableList<PermInfo>.bindCheck(ctx: Context, name: String, desc: String, api: Int, settingsKey: String) {
        if (Build.VERSION.SDK_INT < api) return
        val enabled = Settings.Secure.getString(ctx.contentResolver, settingsKey) ?: ""
        val ok = enabled.contains(ctx.packageName)
        add(PermInfo(name, name.substringAfterLast('.'), PermCategory.SPECIAL, api, ok, desc))
    }

    // function:health — adds a HEALTH PermInfo entry checked via ContextCompat.checkSelfPermission. calls: ContextCompat.checkSelfPermission.
    private fun MutableList<PermInfo>.health(ctx: Context, name: String, desc: String, api: Int) {
        if (Build.VERSION.SDK_INT < api) return
        val ok = ContextCompat.checkSelfPermission(ctx, name) == PackageManager.PERMISSION_GRANTED
        add(PermInfo(name, name.substringAfterLast('.'), PermCategory.HEALTH, api, ok, desc))
    }

    // function:grantAll — batch-grants every permission via root pm grant, skips SPECIAL ones. calls: getAll, Shell.cmd, LogStore.push.
    fun grantAll(context: Context) {
        val packageName = context.packageName
        for (perm in getAll(context)) {
            if (perm.category == PermCategory.SPECIAL) continue
            val r = Shell.cmd("pm grant $packageName ${perm.name}").exec()
            LogStore.push("PermissionsRegistry: grant ${perm.name} → ${if (r.isSuccess) "ok" else "fail"}")
        }
    }

    // function:openSettings — fires the correct system settings Intent for each SPECIAL permission. calls: context.startActivity.
    fun openSettings(context: Context, permName: String) {
        val intent = when (permName) {
            "android.permission.SYSTEM_ALERT_WINDOW" ->
                Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION, Uri.parse("package:${context.packageName}"))
            "android.permission.WRITE_SETTINGS" ->
                Intent(Settings.ACTION_MANAGE_WRITE_SETTINGS, Uri.parse("package:${context.packageName}"))
            "android.permission.MANAGE_EXTERNAL_STORAGE" ->
                Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, Uri.parse("package:${context.packageName}"))
            "android.permission.ACCESS_NOTIFICATION_POLICY" ->
                Intent(Settings.ACTION_NOTIFICATION_POLICY_ACCESS_SETTINGS)
            "android.permission.PACKAGE_USAGE_STATS" ->
                Intent(Settings.ACTION_USAGE_ACCESS_SETTINGS)
            "android.permission.BIND_NOTIFICATION_LISTENER_SERVICE" ->
                Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS)
            else -> {
                LogStore.push("PermissionsRegistry: no settings screen for $permName")
                return
            }
        }
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        try {
            context.startActivity(intent)
        } catch (e: Throwable) {
            LogStore.push("PermissionsRegistry: openSettings failed for $permName: ${e.message}")
        }
    }

    // function:toMapList — converts the full permission list to a list of Maps for MethodChannel serialization back to Flutter. calls: getAll.
    fun toMapList(context: Context): List<Map<String, Any>> = getAll(context).map {
        mapOf(
            "name"        to it.name,
            "shortName"   to it.shortName,
            "category"    to it.category.name,
            "minApi"      to it.minApi,
            "granted"     to it.granted,
            "description" to it.description
        )
    }
}