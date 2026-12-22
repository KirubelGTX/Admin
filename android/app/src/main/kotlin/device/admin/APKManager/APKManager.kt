package device.admin

import android.content.Context

// APKManager.kt — startup + shared helpers for the Apps/Process feature.
// Holds appContext, uid lookups and init() that loads every list.
// All real work lives in the APKManager/ folder files.
object APKManager {
    // appContext — app context saved at init(), used by the other files 🐏
    internal var appContext: Context? = null

    // function:getUidForPackage — real Linux UID of a package, null on failure. calls: PackageManager.getApplicationInfo.
    internal fun getUidForPackage(ctx: Context, packageName: String): Int? {
        return try { ctx.packageManager.getApplicationInfo(packageName, 0).uid } catch (e: Throwable) { null }
    }

    // function:isSystemUid — true if the package runs under UID 1000 (system). calls: PackageManager.getApplicationInfo.
    internal fun isSystemUid(packageName: String): Boolean {
        val ctx = appContext ?: return false
        return try { ctx.packageManager.getApplicationInfo(packageName, 0).uid == 1000 } catch (e: Throwable) { false }
    }

    // function:init — loads all lists and fills the apps cache. calls: every load(), Redlist.enforceAll, Scanner.getInstalledApps, Focus.startBackupPoller.
    fun init(ctx: Context) {
        appContext = ctx
        Blacklist.load()
        Greylist.load()
        Locked.load()
        Redlist.load()
        Imprisoned.load()
        Dependencies.load()
        Dependencies.migrateNetworkDeps()
        AppVolume.load()
        AutoKill.load()
        Protection.load()
        Thread { Redlist.enforceAll(ctx) }.start()

        Thread {
            Scanner.cachedApps = Scanner.getInstalledApps(ctx)
            LogStore.push("APKManager: initial apps cache filled (${Scanner.cachedApps.size} apps)")
        }.start()

        Focus.startBackupPoller()
    }
}