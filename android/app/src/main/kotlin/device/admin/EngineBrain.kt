package device.admin

import androidx.annotation.Keep


// EngineBrain.kt — the immortal brain of the admin app. boots hotspot listeners,
// trust receivers, inotify watcher, and protocol manager. survives SIGKILL
// because it lives outside MainActivity. every major system event routes
// through here before Dart ever sees it. clipboard is now owned by a separate
// daemon (ClipboardListener) that talks to the PC directly. 🧠
object EngineBrain {

    var logUpdateChannel: ((String, Any?) -> Unit)? = null

    // 🎧 live HEADSET/A2DP profile proxies, kept alive whole app lifetime — used
    // instead of getConnectionState (which crashes on non-GATT profiles on this build)
    private var protocolManager: ProtocolManager? = null

    var appContext: android.content.Context? = null

    // linkMode — "ble" or "ap", app-wide link mode, default "ble" 🎚️
    @Volatile
    private var linkMode: String = "ble"

    // linkModeSubscribers — callbacks fired whenever linkMode flips 📣
    private val linkModeSubscribers = mutableListOf<(String) -> Unit>()

    // function:getLinkMode — returns current link mode ("ble" or "ap"). calls: nothing.
    fun getLinkMode(): String = linkMode

    // function:setLinkMode — flips the flag and notifies every subscriber. calls: linkModeSubscribers.
    fun setLinkMode(newMode: String) {
        if (newMode != "ble" && newMode != "ap") return
        if (newMode == linkMode) return
        linkMode = newMode
        android.util.Log.d(TAG, "linkMode changed to $newMode 🎚️")
        LogStore.push("🎚️ link mode -> $newMode")
        linkModeSubscribers.toList().forEach { it(newMode) }
    }

    // function:onLinkModeChanged — registers a callback fired on every mode flip. calls: nothing.
    fun onLinkModeChanged(cb: (String) -> Unit) {
        linkModeSubscribers.add(cb)
    }

    

    // 🎧 live HEADSET/A2DP profile proxies, kept alive whole app lifetime — used
    // instead of getConnectionState (which crashes on non-GATT profiles on this build)
    @Volatile
    private var headsetProxy: android.bluetooth.BluetoothHeadset? = null
    @Volatile
    private var a2dpProxy: android.bluetooth.BluetoothA2dp? = null

    // screenLockReceiver — holds the ScreenLockReceiver instance so GC can't eat it and we never double-register. 🔒
    @Volatile
    private var screenLockReceiver: ScreenLockReceiver? = null

    private const val TAG = "EngineBrain"

    // brokerFullyRegistered — flips true once MainActivity's full broker handler
    // (15+ commands) claims "device.admin/broker". guards our skinny headless
    // version below so it never silently overwrites the full one. 🚦
    @Volatile
    var brokerFullyRegistered = false

    // function:fixAutoFileSenderMac — checks if /data/admin/LocalBlaster/auto exists,
    // logs error if not, copies it to /data/admin/LocalBlaster/auto if yes.
    // calls: Shell.cmd, android.util.Log.
    private fun fixAutoFileSenderMac() {
        val srcFile = java.io.File("/data/admin/LocalBlaster/auto")
        if (!srcFile.exists()) {
            android.util.Log.d(TAG, "auto file not found")
            return
        }
        Shell.cmd(
            "mkdir -p /data/admin/LocalBlaster",
            "cp /data/admin/LocalBlaster/auto /data/admin/LocalBlaster/auto"
        ).exec()
    }



    // function:init — boots all subsystems: hotspot, connections, trust receiver, filetransfer, focustracker, apkmanager, reminders, protocol. calls: HotspotManager.init, etc.
    fun init() {
        TouchEventBridge.start()
        // force-load DaemonSocket native lib now so its supervisor starts immediately 🧠
        DaemonSocket.isConnected()
        Shell.cmd("mkdir -p /data/admin/Configurations/Main", "chmod -R 777 /data/admin/Configurations").exec()
        Shell.cmd("cmd notification allow_listener device.admin/device.admin.NotifTracker").exec()
        Shell.cmd("mkdir -p /data/admin/NotificationHistory", "chmod -R 777 /data/admin/NotificationHistory").exec()
        IconManagerBridge // touch so IconManager JNI lib loads at startup 🖼️
        SocketManager.start()
        fixAutoFileSenderMac()


        // 🧠 Hotspot brain — HotspotManager owns its own listener + boot check now!
        val ctx = appContext
        if (ctx != null) {
            HotspotManager.init(ctx)
        }

        // 📡 Immortal ADB debug toggle watcher — fires whenever ANYONE flips wireless debugging!
        if (ctx != null) {
            val currentStatus = ConnectionsManager.isWirelessDebugOn(ctx)
            val statusText = if (currentStatus) "ON 🟢" else "OFF 🔴"
            postLogUpdate("📡 Wireless debugging is currently $statusText")

            ConnectionsManager.startDebugToggleWatcher(ctx) { isOn ->
                val state = if (isOn) "ON 🟢" else "OFF 🔴"
                postLogUpdate("📡 Wireless debugging was turned $state")
            }
        }




        // 🔐 Immortal YES/NO trust receiver — survives SIGKILL because it lives in EngineBrain!
        val trustFilter = android.content.IntentFilter().apply {
            addAction("device.admin.TRUST_YES")
            addAction("device.admin.TRUST_NO")
        }
        ctx?.registerReceiver(object : android.content.BroadcastReceiver() {
            override fun onReceive(context: android.content.Context, intent: android.content.Intent) {
                val mac = intent.getStringExtra("mac") ?: return
                when (intent.action) {
                    "device.admin.TRUST_YES" -> {
                        android.util.Log.d("EngineBrain", "user trusted $mac — noted")
                    }
                    "device.admin.TRUST_NO" -> {
                        android.util.Log.d("EngineBrain", "user rejected $mac — ignoring 😴")
                    }
                }
            }
        }, trustFilter, android.content.Context.RECEIVER_NOT_EXPORTED)

        // 🔒 Immortal screen lock/unlock receiver — fires cm:AC locked/unlocked to PC!
        if (ctx != null && screenLockReceiver == null) {
            screenLockReceiver = ScreenLockReceiver()
            val lockFilter = android.content.IntentFilter().apply {
                addAction(android.content.Intent.ACTION_SCREEN_OFF)
                addAction(android.content.Intent.ACTION_SCREEN_ON)
            }
            ctx.registerReceiver(screenLockReceiver, lockFilter, android.content.Context.RECEIVER_NOT_EXPORTED)
            android.util.Log.d(TAG, "🔒 ScreenLockReceiver registered")
        }

        

        // wire FileTransferManager so it can blast files to PC 📦
        FileTransferManager.init { msg ->
            Thread { DaemonSocket.sendMessage(msg) }.start()
        }

        // wire FocusTracker so it can deliver focus changes to APKManager 🎯
        FocusTracker.init()

        // wire Reminders — loads from disk, schedules daily notifications 🔔
        if (ctx != null) {
            try {
                Reminders.init(ctx)
            } catch (e: Throwable) {
                android.util.Log.e(TAG, "Reminders init failed", e)
            }
            try {
                LocationTracker.init(ctx)
            } catch (e: Throwable) {
                android.util.Log.e(TAG, "LocationTracker init failed", e)
            }
        }

        // wire APKManager so the Apps/Process page has data + live updates 📱
        if (ctx != null) {
            try {
                APKManager.init(ctx)
            } catch (e: Throwable) {
                android.util.Log.e(TAG, "APKManager init failed", e)
            }
        }

        // wire Daemons — list + start/stop/restart from Daemons.list 🧠

        // wire ProtocolManager — Kotlin handles all logic before Dart sees anything 🧠
        protocolManager = ProtocolManager(
            sendToDaemon = { msg -> Thread { DaemonSocket.sendMessage(msg) }.start() },
            isHotspotOn = {
                try {
                    val wm = MainActivity.instance?.getSystemService(android.net.wifi.WifiManager::class.java)
                    val m = android.net.wifi.WifiManager::class.java.getDeclaredMethod("getWifiApState")
                    m.isAccessible = true
                    (m.invoke(wm) as? Int) == 13
                } catch (e: Exception) { false }
            },
            execAsRoot = { cmd ->
                val r = Shell.cmd(cmd).exec()
                r.out.joinToString("\n")
            },

            getCachedHash = {
                MainActivity.cachedMasterHash ?: "dead"
            }
        )

        // 🚀 fire-and-forget booster — returns immediately, runs boost.sh in bg thread
        ctx?.let { Booster.boost(it) }

        // 🚀 fire-and-forget commands — scans /data/admin/Commands/*.sh and launches each detached
        Commands.init()
    }

    // function:checkTrustedAndDeploy — device connected, no-op (almighty owns daemon lifecycle). calls: nothing.
    fun checkTrustedAndDeploy(macs: List<String>) {
        android.util.Log.d("EngineBrain", "device connected — no-op (almighty owns daemons)")
    }

    



    // function:pushWddDevices — pushes adb device list to Dart via logUpdateChannel. calls: logUpdateChannel.invokeMethod.
    fun pushWddDevices(serials: List<String>) {
        LogStore.push("wdd:" + serials.joinToString(","))
    }











    private fun showWatcherNotification() {
        try {
            val context = appContext ?: return
            val channelId = "watcher_channel"
            if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.O) {
                val channel = android.app.NotificationChannel(
                    channelId, "Watcher", android.app.NotificationManager.IMPORTANCE_DEFAULT
                )
                val nm = context.getSystemService(android.app.NotificationManager::class.java)
                nm.createNotificationChannel(channel)
            }
            val notification = androidx.core.app.NotificationCompat.Builder(context, channelId)
                .setSmallIcon(android.R.drawable.ic_dialog_info)
                .setContentTitle("Watcher")
                .setContentText("📡 watcher touched")
                .setAutoCancel(true)
                .build()
            NotificationSoundPlayer.play(context)
            androidx.core.app.NotificationManagerCompat.from(context).notify(42, notification)
        } catch (e: Exception) {}
    }

    // 🧠 Immortal Protocol Brain that survives SIGKILL! reuses the instance built in init() —
    // only builds a fresh one if init() somehow never ran (headless edge case).
    private fun getImmortalBrain(): ProtocolManager {
        if (protocolManager != null) return protocolManager!!
        protocolManager = ProtocolManager(
            sendToDaemon = { msg -> Thread { DaemonSocket.sendMessage(msg) }.start() },
            isHotspotOn = {
                try {
                    val ctx = appContext ?: MainActivity.instance
                    val wm = ctx?.getSystemService(android.net.wifi.WifiManager::class.java)
                    val m = android.net.wifi.WifiManager::class.java.getDeclaredMethod("getWifiApState")
                    m.isAccessible = true
                    (m.invoke(wm) as? Int) == 13
                } catch (e: Throwable) { false }
            },
            execAsRoot = { cmd -> Shell.cmd(cmd).exec().out.joinToString("\n") },

            getCachedHash = { 
                try { MainActivity.cachedMasterHash ?: "dead" } catch (e: Throwable) { "dead" }
            }
        )
        return protocolManager!!
    }

    @Keep
    @JvmStatic
    fun onFileWatcherSignal(signal: String) {
        // recreate FileWatcher.txt immediately so inotify has something fresh to watch next time 🔄
        try {
            Shell.cmd("touch /sdcard/admin/FileWatcher.txt", "chmod 666 /sdcard/admin/FileWatcher.txt").exec()
        } catch (e: Throwable) {
            android.util.Log.e("EngineBrain", "failed to recreate FileWatcher.txt: ${e.message}", e)
        }

        if (signal == "fo:fn") {
            FileTransferManager.onDaemonFinished()
        } else if (signal.startsWith("fo:err|")) {
            val reason = signal.removePrefix("fo:err|")
            postLogUpdate("❌ Daemon send failed: $reason")
            FileTransferManager.onDaemonError()
        }
    }

    @Keep
    @JvmStatic
    fun postLogUpdate(signal: String) {
        if (signal == "touched") {
            showWatcherNotification()
            try {
                val r = Shell.cmd("cat /data/admin/message.txt").exec()
                val content = r.out.joinToString("\n").ifEmpty { "[empty]" }
                // 🧠 Brain handles the raw line immediately, even if UI is dead!
                val display = getImmortalBrain().processRawLine(content)
                LogStore.push(display)
                android.os.Handler(android.os.Looper.getMainLooper()).post {
                    logUpdateChannel?.invoke("logUpdate", display)
                }
            } catch (e: Exception) {
                android.util.Log.e(TAG, "postLogUpdate touched failed: ${e.message}")
            }
        } else {
            val display = getImmortalBrain().processRawLine(signal)
            LogStore.push(display)
            android.os.Handler(android.os.Looper.getMainLooper()).post {
                logUpdateChannel?.invoke("logUpdate", display)
            }
        }
    }
}