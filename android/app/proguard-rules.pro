# Keep androidx lifecycle + startup (R8 strips these, causes ClassNotFoundException crash)
-keep class androidx.lifecycle.** { *; }
-keep class androidx.startup.** { *; }

# JNI bridge classes — native does FindClass("device/admin/X") + GetStaticMethodID
-keep class device.admin.SocketManager
-keep class device.admin.DaemonSocket
-keep class device.admin.FileManagerBridge
-keep class device.admin.FocusTracker
-keep class device.admin.AlarmSocketBridge
-keep class device.admin.IconManagerBridge
-keep class device.admin.NotifManagerBridge
-keep class device.admin.ReminderSocketBridge
-keep class device.admin.SUS
-keep class device.admin.EngineBrain
-keep class device.admin.Shell

-keepclassmembers class device.admin.SocketManager      { @kotlin.jvm.JvmStatic <methods>; }
-keepclassmembers class device.admin.DaemonSocket       { @kotlin.jvm.JvmStatic <methods>; }
-keepclassmembers class device.admin.FileManagerBridge  { @kotlin.jvm.JvmStatic <methods>; }
-keepclassmembers class device.admin.FocusTracker       { @kotlin.jvm.JvmStatic <methods>; }
-keepclassmembers class device.admin.AlarmSocketBridge  { @kotlin.jvm.JvmStatic <methods>; }
-keepclassmembers class device.admin.IconManagerBridge  { @kotlin.jvm.JvmStatic <methods>; }
-keepclassmembers class device.admin.NotifManagerBridge { @kotlin.jvm.JvmStatic <methods>; }
-keepclassmembers class device.admin.ReminderSocketBridge { @kotlin.jvm.JvmStatic <methods>; }
-keepclassmembers class device.admin.SUS                { @kotlin.jvm.JvmStatic <methods>; }
-keepclassmembers class device.admin.EngineBrain        { @kotlin.jvm.JvmStatic <methods>; }

# Keep all native method declarations (JNI symbol names must match)
-keepclasseswithmembernames,includedescriptorclasses class * { native <methods>; }

# Keep @Keep annotated members
-keepclassmembers,allowoptimization class * {
    @androidx.annotation.Keep <fields>;
    @androidx.annotation.Keep <methods>;
}