// Connections.kt — logic for the wireless ADB "Connections" page.
// Uses ServiceManager to grab hidden IAdbManager (system UID = no reflection block needed).
// Reads wifi IP + adb wireless port, and on-demand detects paired/connected devices.
// Registers broadcast receivers for live paired/connected device updates while page is open.
// Watches adb_wifi_enabled via ContentObserver so EngineBrain gets notified when anyone flips it.
// Exposes everything to Dart via connectionCh MethodChannel. Pairing-code flow comes later.

package device.admin

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.net.ConnectivityManager
import android.net.LinkAddress
import android.os.IBinder
import android.provider.Settings


// object:ConnectionsManager — singleton owning all wireless ADB connection logic.
// calls: ServiceManager.getService, IAdbManager.Stub.asInterface, ConnectivityManager, Settings.Global.
object ConnectionsManager {

    private var eventSink: ((String, Any?) -> Unit)? = null
    private var receiver: BroadcastReceiver? = null
    private var currentIp: String = ""

    // function:init — stores the callback used to push live events to UI. calls: nothing.
    fun init(channel: (String, Any?) -> Unit) {
        eventSink = channel
    }

    // function:getAdbManager — grabs the hidden IAdbManager via ServiceManager reflection.
    // calls: ServiceManager.getService, IAdbManagerStub.asInterface (via reflection).
    private fun getAdbManager(): Any? {
        val serviceManagerClass = Class.forName("android.os.ServiceManager")
        val getServiceMethod = serviceManagerClass.getMethod("getService", String::class.java)
        val binder = getServiceMethod.invoke(null, "adb") as? IBinder
        if (binder == null) return null
        val stubClass = Class.forName("android.debug.IAdbManager\$Stub")
        val asInterface = stubClass.getMethod("asInterface", IBinder::class.java)
        return asInterface.invoke(null, binder)
    }

    // function:isWirelessDebugOn — reads adb_wifi_enabled from Settings.Global.
    // returns true if wireless debugging is currently on. calls: Settings.Global.getInt.
    fun isWirelessDebugOn(context: Context): Boolean {
        return Settings.Global.getInt(context.contentResolver, "adb_wifi_enabled", 0) == 1
    }

    // function:setWirelessDebug — toggles adb_wifi_enabled on/off via Settings.Global.
    // calls: Settings.Global.putInt.
    fun setWirelessDebug(context: Context, enabled: Boolean) {
        Settings.Global.putInt(context.contentResolver, "adb_wifi_enabled", if (enabled) 1 else 0)
    }

    // function:isUsbDebugOn — reads adb_enabled from Settings.Global, true if USB debugging is on. calls: Settings.Global.getInt.
    fun isUsbDebugOn(context: Context): Boolean {
        return Settings.Global.getInt(context.contentResolver, "adb_enabled", 0) == 1
    }

    // function:setUsbDebug — writes adb_enabled on/off in Settings.Global. calls: Settings.Global.putInt.
    fun setUsbDebug(context: Context, enabled: Boolean) {
        Settings.Global.putInt(context.contentResolver, "adb_enabled", if (enabled) 1 else 0)
    }

    // function:getOwnApMac — reads phone's own ap0 interface mac via "ip link show ap0", used as sender mac for SWITCH LOCAL. calls: Shell.cmd.
    fun getOwnApMac(): String? {
        return try {
            val out = device.admin.Shell.cmd("ip link show ap0").exec().out
            val line = out.firstOrNull { it.trim().startsWith("link/ether") } ?: return null
            line.trim().split(Regex("\\s+")).getOrNull(1)
        } catch (e: Exception) {
            null
        }
    }

    // function:getIpAddress — reads current WiFi IPv4 address via ConnectivityManager.
    // returns ip string or null if no active link. calls: ConnectivityManager.getLinkProperties.
    fun getIpAddress(context: Context): String? {
        val cm = context.getSystemService(Context.CONNECTIVITY_SERVICE) as ConnectivityManager
        val network = cm.activeNetwork ?: return null
        val props = cm.getLinkProperties(network) ?: return null
        for (addr: LinkAddress in props.linkAddresses) {
            val ip = addr.address.hostAddress ?: continue
            if (ip.contains(".")) {
                currentIp = ip // store for broadcast receiver use
                return ip // ipv4 only
            }
        }
        return null
    }

    // function:getPort — reads service.adb.tls.port with getprop, returns the port or 0 if empty. calls: Shell.cmd.
    fun getPort(): Int {
        return try {
            device.admin.Shell.cmd("getprop service.adb.tls.port").exec().out.firstOrNull()?.trim()?.toIntOrNull() ?: 0
        } catch (e: Exception) {
            android.util.Log.e("ConnectionsManager", "getPort FAILED: ${e.message}")
            0
        }
    }

    // function:getPairedDevices — calls IAdbManager.getPairedDevices() via reflection.
    // returns list of maps (name, guid, connected) or empty list on failure. calls: getAdbManager.
    fun getPairedDevices(): List<Map<String, String>> {
        val result = ArrayList<Map<String, String>>()
        try {
            val mgr = getAdbManager() ?: return result
            val method = mgr.javaClass.getMethod("getPairedDevices")
            val raw = method.invoke(mgr) ?: return result
            // real Google source returns FingerprintAndPairDevice[] array — smali confirmed
            if (raw is Array<*>) {
                for (item in raw) {
                    if (item == null) continue
                    val fpField = item.javaClass.getField("keyFingerprint")
                    val devField = item.javaClass.getField("device")
                    val keyFingerprint = fpField.get(item) as? String ?: ""
                    val device = devField.get(item) ?: continue
                    val nameField = device.javaClass.getField("name")
                    val guidField = device.javaClass.getField("guid")
                    val connectedField = device.javaClass.getField("connected")
                    val name = nameField.get(device) as? String ?: ""
                    val guid = guidField.get(device) as? String ?: ""
                    val connected = connectedField.get(device) as? Boolean ?: false
                    result.add(mapOf("name" to name, "guid" to guid, "connected" to connected.toString()))
                }
            }
        } catch (e: Exception) {
            // swallow — return whatever we collected, empty list on total failure
        }
        return result
    }

    // function:startDeviceDetection — registers broadcast receiver for live paired + connected
    // device updates, and fires one immediate detection pass. calls: registerReceiver, pushDevices.
    fun startDeviceDetection(context: Context) {
        if (receiver != null) return // already running, don't double-register
        receiver = object : BroadcastReceiver() {
            override fun onReceive(ctx: Context, intent: Intent) {
                when (intent.action) {
                    "com.android.server.adb.WIRELESS_DEBUG_PAIRING_RESULT" -> {
                        val status = intent.getIntExtra("status", 0)
                        when (status) {
                            3 -> {
                                val code = intent.getStringExtra("pairing_code") ?: ""
                                pushPairingCode(code)
                            }
                            4 -> {
                                val port = intent.getIntExtra("adb_port", 0)
                                eventSink?.invoke("pairingDone", "Connected! Use $currentIp:$port")
                            }
                            1 -> {
                                eventSink?.invoke("pairingDone", "Pairing successful! 🎉")
                            }
                            0, 2 -> {
                                eventSink?.invoke("pairingFailed", "Pairing failed or cancelled")
                            }
                        }
                    }
                    else -> pushDevices(intent)
                }
            }
        }
        val filter = IntentFilter().apply {
            addAction("android.debug.action.WIRELESS_DEBUG_PAIRED_DEVICES_ACTION")
            addAction("com.android.server.adb.WIRELESS_DEBUG_STATUS")
            addAction("com.android.server.adb.WIRELESS_DEBUG_PAIRING_RESULT")
        }
        context.registerReceiver(receiver, filter, Context.RECEIVER_EXPORTED)
    }

    // function:stopDeviceDetection — unregisters the broadcast receiver when page closes.
    // calls: unregisterReceiver.
    fun stopDeviceDetection(context: Context) {
        receiver?.let {
            context.unregisterReceiver(it)
            receiver = null
        }
    }

    // function:unpairDevice — calls IAdbManager.unpairDevice(guid) via reflection to disconnect a paired device.
    // calls: getAdbManager.
    fun unpairDevice(guid: String): Boolean {
        return try {
            val mgr = getAdbManager() ?: return false
            val method = mgr.javaClass.getMethod("unpairDevice", String::class.java)
            method.invoke(mgr, guid)
            true
        } catch (e: Exception) {
            false
        }
    }

    // function:enablePairingCode — calls IAdbManager.enablePairingByPairingCode() via reflection to start pairing. returns true on success.
    // calls: getAdbManager.
    fun enablePairingCode(): Boolean {
        return try {
            val mgr = getAdbManager() ?: return false
            val method = mgr.javaClass.getMethod("enablePairingByPairingCode")
            method.invoke(mgr)
            android.util.Log.d("ConnectionsManager", "enablePairingByPairingCode SUCCESS")
            true
        } catch (e: Exception) {
            android.util.Log.e("ConnectionsManager", "enablePairingByPairingCode FAILED: ${e.message}")
            false
        }
    }

    // function:disablePairing — calls IAdbManager.disablePairing() via reflection to cancel pairing. calls: getAdbManager.
    fun disablePairing(): Boolean {
        return try {
            val mgr = getAdbManager() ?: return false
            val method = mgr.javaClass.getMethod("disablePairing")
            method.invoke(mgr)
            true
        } catch (e: Exception) {
            false
        }
    }

    // function:pushPairingCode — fires when WIRELESS_DEBUG_PAIRING_RESULT broadcast arrives, sends pairing code to Dart.
    // calls: eventSink.invokeMethod.
    fun pushPairingCode(code: String) {
        eventSink?.invoke("pairingCode", code)
    }

    // function:pushDevices — any relevant broadcast fires, just re-fetch fresh paired list and send to Dart.
    // calls: getPairedDevices, eventSink.invokeMethod.
    private fun pushDevices(intent: Intent) {
        eventSink?.invoke("pairedDevices", getPairedDevices())
    }

    private var debugToggleObserver: android.database.ContentObserver? = null

    // function:startDebugToggleWatcher — registers a ContentObserver on adb_wifi_enabled so the system calls us the moment anyone flips the toggle. calls: context.contentResolver.registerContentObserver, onDebugToggled.
    fun startDebugToggleWatcher(context: Context, onDebugToggled: (Boolean) -> Unit) {
        if (debugToggleObserver != null) return
        val uri = android.provider.Settings.Global.getUriFor("adb_wifi_enabled")
        debugToggleObserver = object : android.database.ContentObserver(android.os.Handler(android.os.Looper.getMainLooper())) {
            override fun onChange(selfChange: Boolean) {
                val isOn = isWirelessDebugOn(context)
                onDebugToggled(isOn)
            }
        }
        context.contentResolver.registerContentObserver(uri, false, debugToggleObserver!!)
    }

    // function:stopDebugToggleWatcher — unregisters the ContentObserver when no longer needed. calls: context.contentResolver.unregisterContentObserver.
    fun stopDebugToggleWatcher(context: Context) {
        debugToggleObserver?.let {
            context.contentResolver.unregisterContentObserver(it)
            debugToggleObserver = null
        }
    }
}