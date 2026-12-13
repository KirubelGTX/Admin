// HotspotManager.kt — owns everything hotspot related. can turn hotspot on/off,
// read connected clients from kernel ARP table, and notify UniversalM when
// a client connects or disconnects. no polling — uses SoftApCallback via
// reflection since app is UID1000. calls: Shell.cmd, UniversalM, HotspotMonitor.
package device.admin

import android.content.Context
import android.util.Log
import java.security.SecureRandom
import java.security.MessageDigest

// object:HotspotManager — singleton that owns all hotspot logic.
// calls: UniversalM.onHotspotLost, UniversalM.onHotspotClientChanged, Shell.cmd.
object HotspotManager {

    private const val TAG = "HotspotManager"

    // shakes fired when a device CONNECTS to hotspot (0→something) 🤝
    val onClientHandshakes = java.util.concurrent.CopyOnWriteArrayList<(() -> Unit)>()
    // shake fired when hotspot itself turns off 📴
    var onHotspotDisabled: (() -> Unit)? = null
    // shake fired when a device disconnects from hotspot 👋
    var onClientDisconnected: (() -> Unit)? = null

    // var:pcMacPath — where we persist the known pc mac address on disk.
    private const val PC_MAC_PATH = "/sdcard/admin/pc_mac.txt"
    // var:receiverMacPath — where LocalBlaster.cc reads the receiver mac for auto-start blasting.
    private const val RECEIVER_MAC_PATH = "/data/admin/LocalBlaster/receiver.txt"

    // function:init — registers SoftApCallback via reflection to watch client changes.
    // must be called once from MainActivity after app starts.
    // calls: WifiManager.registerSoftApCallback, onClientsChanged.
    // var:notifChannelCreated — makes sure we only create the channel once.
    private var notifChannelCreated = false

    // var:enforceHotspot — public flag, settable from any other kotlin file. when true, enforcer turns hotspot back on after it goes OFF.
    @Volatile var enforceHotspot: Boolean = false

    // function:notify — posts a hotspot status notification with given title and message.
    // calls: NotificationManager.notify, NotificationChannel.
    private fun notify(ctx: Context, title: String, msg: String) {
        val nm = ctx.getSystemService(android.app.NotificationManager::class.java)
        if (!notifChannelCreated) {
            val ch = android.app.NotificationChannel(
                "hotspot_events", "Hotspot Events",
                android.app.NotificationManager.IMPORTANCE_DEFAULT
            )
            nm.createNotificationChannel(ch)
            notifChannelCreated = true
        }
        val notif = android.app.Notification.Builder(ctx, "hotspot_events")
            .setSmallIcon(android.R.drawable.ic_dialog_info)
            .setContentTitle(title)
            .setContentText(msg)
            .setAutoCancel(true)
            .build()
        NotificationSoundPlayer.play(ctx)
        nm.notify(System.currentTimeMillis().toInt(), notif)
    }

    fun init(ctx: Context) {
        try {
            val wifiManager = ctx.getSystemService(android.net.wifi.WifiManager::class.java)
            val callbackClass = Class.forName("android.net.wifi.WifiManager\$SoftApCallback")
            val proxy = java.lang.reflect.Proxy.newProxyInstance(
                callbackClass.classLoader,
                arrayOf(callbackClass)
            ) { _, method, args ->
                if (method.name == "onConnectedClientsChanged") {
                    val clients = args?.lastOrNull() as? List<*>
                    val count = clients?.size ?: 0
                    // try to pull each client's MAC via reflection; null if any fail 📡
                    val cbMacs: List<String>? = try {
                        if (clients == null || clients.isEmpty()) emptyList()
                        else {
                            val macs = clients.map { c ->
                                try {
                                    val m = c?.javaClass?.getMethod("getMacAddress")
                                    (m?.invoke(c) as? String)?.takeIf { it.isNotBlank() && it != "02:00:00:00:00:00" }
                                } catch (e: Throwable) { null }
                            }
                            if (macs.all { it != null }) macs.filterNotNull() else null
                        }
                    } catch (e: Throwable) { null }
                    Log.d(TAG, "softap callback fired — $count client(s), cbMacs=$cbMacs 👀")
                    onClientsChanged(count, cbMacs)
                }
                null
            }
            val registerMethod = android.net.wifi.WifiManager::class.java.getMethod(
                "registerSoftApCallback",
                java.util.concurrent.Executor::class.java,
                callbackClass
            )
            val executor = ctx.mainExecutor
            registerMethod.invoke(wifiManager, executor, proxy)
            Log.d(TAG, "SoftApCallback registered ✅")
        } catch (e: Exception) {
            Log.e(TAG, "init failed: ${e.message}")
        }

        // WIFI_AP_STATE_CHANGED listener — ON resets counter + pushes to Dart; OFF soft-restarts (1s), 3 OFF in 60s hard-resets (stop → 5s → startHot)
        val hotspotFilter = android.content.IntentFilter("android.net.wifi.WIFI_AP_STATE_CHANGED")
        ctx.registerReceiver(object : android.content.BroadcastReceiver() {
            override fun onReceive(context: android.content.Context, intent: android.content.Intent) {
                val state = intent.getIntExtra("wifi_state", 11)
                if (state != 13 && state != 11) return
                val isOn = (state == 13)
                android.os.Handler(android.os.Looper.getMainLooper()).post {
                    try {
                        EngineBrain.logUpdateChannel?.invoke("hotspotChanged", isOn)
                    } catch (e: Throwable) {}
                }
                if (isOn) return
                // hotspot OFF (app-triggered OR external) → reset clipboard daemon + CASHMEM clip blocks 🔄
                lastClientCount = 0
                connectedMacs = emptyList()
                fireClipboardReset()
                fireNotifReset()
                // enforcer — only turns hotspot back on if flag is ON �
                if (enforceHotspot) {
                    Log.d(TAG, "enforceHotspot ON — bringing hotspot back up 🔄")
                    startHot()
                }
            }
        }, hotspotFilter)



        // boot: seed connectedMacs from current hotspot state 📋
        Thread {
            if (isHotspotOn(ctx)) {
                val existing = getConnected(ctx)
                connectedMacs = existing
                Log.d(TAG, "boot: hotspot on, seeded connectedMacs=$existing 📋")
            } else {
                connectedMacs = emptyList()
                Log.d(TAG, "boot: hotspot off, connectedMacs cleared 📋")
            }
        }.start()
    }

    // function:onClientsChanged — fired by SoftApCallback when client count changes.
    // if 0 clients → restart bluetooth dance loop via BluetoothConnection.init.
    // calls: BluetoothConnection.init.
    // var:pendingClientCheck — debounce handler so dual-band double-fires don't confuse us.
    private val debounceHandler = android.os.Handler(android.os.Looper.getMainLooper())
    private var pendingClientCheck: Runnable? = null
    // var:lastClientCount — last seen client count, used to detect when a device disconnects 📉
    @Volatile private var lastClientCount = 0
    // var:lastResetAt — timestamp of last clipboard reset, dedups double-fire (count→0 + OFF) 🕒
    @Volatile private var lastResetAt = 0L
    // var:connectedMacs — last known list of MACs on the hotspot, used for join/leave diffs 📋
    @Volatile private var connectedMacs: List<String> = emptyList()
    @Volatile
    private var macGrabberThread: Thread? = null



    // function:fireNotifReset — calls NotifManagerBridge.resetState() on a thread,
    // logs the summary line. no own dedup — piggybacks on fireClipboardReset's 2s gate
    // since both are always called together. calls: NotifManagerBridge.resetState, LogStore.push.
    private fun fireNotifReset() {
        Thread {
            try {
                val summary = NotifManagerBridge.resetState()
                LogStore.push("🔔 notif reset → $summary")
            } catch (e: Throwable) {
                LogStore.push("❌ notif reset failed: ${e.message}")
            }
        }.start()
    }

    // function:fireClipboardReset — opens LocalSocket to clipboard daemon, sends "reset",
    // logs reply. dedup: skips if a reset fired <2s ago (covers count→0 then OFF double-fire).
    // calls: LocalSocket.connect, LogStore.push.
    private fun fireClipboardReset() {
        val now = System.currentTimeMillis()
        if (now - lastResetAt < 2000L) return
        lastResetAt = now
        Thread {
            try {
                val sock = android.net.LocalSocket()
                sock.connect(android.net.LocalSocketAddress(
                    "/data/admin/clipboard/command",
                    android.net.LocalSocketAddress.Namespace.FILESYSTEM))
                sock.outputStream.write("reset\n".toByteArray())
                sock.outputStream.flush()
                val replyBytes = ByteArray(256)
                val rn = sock.inputStream.read(replyBytes)
                val reply = if (rn > 0) String(replyBytes, 0, rn).trim() else "(no reply)"
                LogStore.push("📋 clipboard reset → $reply")
                sock.close()
            } catch (e: Throwable) {
                LogStore.push("❌ clipboard reset failed: ${e.message}")
            }
        }.start()
    }

    private fun onClientsChanged(count: Int, cbMacs: List<String>?) {
        // cancel previous pending fire, only act on the last one after 300ms
        pendingClientCheck?.let { debounceHandler.removeCallbacks(it) }
        val run = Runnable {
            val ctx = EngineBrain.appContext ?: return@Runnable
            // restart LocalBlaster via almighty on every client change — first ask via RESUME so it flushes partial transfer state, then restart 🔄
            Thread {
                val completer = java.util.concurrent.CompletableFuture<Boolean>()
                var listener: ((String) -> Unit)? = null
                var gotReply = false
                try {
                    listener = { line ->
                        if ((line.contains("RESUMED") || line.contains("ER01")) && !completer.isDone) {
                            completer.complete(true)
                        }
                    }
                    LogStore.addListener(listener!!)
                    val sent = DaemonSocket.sendCommand("RESUME")
                    if (sent) {
                        gotReply = try { completer.get(3, java.util.concurrent.TimeUnit.SECONDS) } catch (e: Exception) { false }
                    }
                } finally {
                    if (listener != null) LogStore.removeListener(listener!!)
                }
                LogStore.push("📶 HotspotManager: RESUME → ${if (gotReply) "ok" else "no reply (3s)"}")
                val r = Shell.restart("LocalBlaster").exec()
                val reply = r.out.joinToString(" ").trim().ifEmpty { "(no reply)" }
                LogStore.push("📶 HotspotManager: RESTART LocalBlaster → $reply")
            }.start()
            // if a device disappeared since last check, reset clipboard daemon + CASHMEM clip blocks 🔄
            if (count < lastClientCount) {
                fireClipboardReset()
                fireNotifReset()
            }
            lastClientCount = count
            // resolve fresh MAC list: use callback MACs if valid, else fall back to ARP+ping after 1s 📋
            val resolved: List<String> = if (cbMacs != null && cbMacs.size == count) {
                cbMacs
            } else {
                try { Thread.sleep(1000) } catch (e: InterruptedException) {}
                try { getConnected(ctx) } catch (e: Throwable) { emptyList() }
            }
            // diff vs last known list → log joins + leaves 📋
            val previous = connectedMacs
            val leftList = previous.filter { it !in resolved }
            val joinedList = resolved.filter { it !in previous }
            for (mac in leftList) {
                LogStore.push("📴 device left hotspot: $mac")
                notify(ctx, "📴 Device disconnected", mac)
            }
            if (leftList.isNotEmpty()) writeLastConnectedTime()
            for (mac in joinedList) {
                LogStore.push("📶 device joined hotspot: $mac")
            }
            if (joinedList.isNotEmpty()) writeLastConnectedTime()
            connectedMacs = resolved
            if (count == 0) {
                Log.d(TAG, "no clients — hotspot idle 📡")
                notify(ctx, "📴 Hotspot", "All devices disconnected — 0 connected")
            } else {
                val macs = resolved
                val macList = if (macs.isEmpty()) "unknown" else macs.joinToString(", ")
                Log.d(TAG, "$count client(s) connected — UniversalM will check 👀")
                notify(ctx, "📡 Hotspot — $count device(s)", "MACs: $macList")

                // hotspot client present → flip link mode to ap, BT manager will idle 🎚️
                EngineBrain.setLinkMode("ap")
                Log.d(TAG, "hotspot client connected — flipped linkMode to ap 🎚️")

                EngineBrain.checkTrustedAndDeploy(macs)
                onClientHandshakes.forEach { it.invoke() }
                onClientHandshakes.clear()
                
                // Kill previous zombie thread before starting a new one! 🧟‍♂️
                macGrabberThread?.interrupt()
                
                val t = Thread {
                    var found = false
                    for (attempt in 1..30) {
                        try {
                            val first = getConnected(ctx).firstOrNull()
                            if (first != null) {
                                writeReceiverMac(first)
                                Log.d(TAG, "mac grabbed on attempt $attempt — written to receiver.txt ✅")
                                found = true
                                break
                            } else {
                                Log.d(TAG, "attempt $attempt — no valid mac yet, retrying in 100ms ⏳")
                            }
                        } catch (e: Exception) {
                            Log.e(TAG, "attempt $attempt — mac grab failed: ${e.message}")
                        }
                        try { 
                            Thread.sleep(100) 
                        } catch (e: InterruptedException) { 
                            return@Thread // Clean exit on interrupt! 🛑
                        }
                    }
                    if (!found) Log.d(TAG, "all 30 attempts failed — giving up on receiver.txt write 😔")
                }
                macGrabberThread = t
                t.start()
            }
        }
        pendingClientCheck = run
        debounceHandler.postDelayed(run, 300)
    }

    // function:isHotspotOn — checks current hotspot state via reflection.
    // returns true if hotspot is active. calls: WifiManager.getWifiApState.
    fun isHotspotOn(ctx: Context): Boolean {
        return try {
            val wifiManager = ctx.getSystemService(android.net.wifi.WifiManager::class.java)
            val method = android.net.wifi.WifiManager::class.java.getDeclaredMethod("getWifiApState")
            method.isAccessible = true
            val state = method.invoke(wifiManager) as? Int ?: 11
            state == 13
        } catch (e: Exception) {
            Log.e(TAG, "isHotspotOn failed: ${e.message}")
            false
        }
    }

    // function:getConnected — reads kernel ARP table to get real connected mac addresses.
    // returns list of mac strings, empty if hotspot off or nobody connected.
    // calls: Shell.cmd, isHotspotOn.
    fun getConnected(ctx: Context): List<String> {
        if (!isHotspotOn(ctx)) {
            Log.d(TAG, "hotspot off — returning empty 📴")
            return emptyList()
        }
        return try {
            // ask the phone what IP ap0 has — that's our hotspot subnet prefix
            val apIp = Shell.cmd("ip addr show ap0").exec().out
                .firstOrNull { it.trim().startsWith("inet ") }
                ?.trim()?.removePrefix("inet ")?.substringBefore("/") ?: ""
            // build subnet prefix from first 3 octets e.g. "10.74.27"
            val subnet = apIp.substringBeforeLast(".")
            Log.d(TAG, "hotspot subnet detected: $subnet.x 🌐")
            val result = Shell.cmd("cat /proc/net/arp").exec()
            val candidates = result.out
                .drop(1) // skip header line
                .mapNotNull { line ->
                    val parts = line.trim().split("\\s+".toRegex())
                    // grab ip (parts[0]) and mac (parts[3]), skip zero macs, hotspot subnet only
                    if (parts.size >= 4 && parts[3] != "00:00:00:00:00:00"
                        && subnet.isNotEmpty() && parts[0].startsWith(subnet))
                        Pair(parts[0], parts[3]) else null
                }
            // ping each ip to confirm it is actually alive right now
            val liveMacs = candidates.filter { (ip, _) ->
                val ping = Shell.cmd("ping -c 1 -W 1 $ip").exec()
                ping.isSuccess
            }.map { (_, mac) -> mac }
            Log.d(TAG, "ARP macs found: ${candidates.map{it.second}} — live only: $liveMacs 👀")
            liveMacs
        } catch (e: Exception) {
            Log.e(TAG, "getConnected failed: ${e.message}")
            emptyList()
        }
    }

    // function:getStoredMac — reads the saved pc mac from disk. returns null if not saved yet.
    // calls: File.readText.
    fun getStoredMac(): String? {
        return try {
            val text = java.io.File(PC_MAC_PATH).readText().trim()
            if (text.startsWith("deployed for ")) text.removePrefix("deployed for ") else null
        } catch (e: Exception) { null }
    }

    // function:saveMac — writes pc mac to disk in "deployed for [mac]" format.
    // calls: File.writeText.
    fun saveMac(mac: String) {
        try {
            java.io.File(PC_MAC_PATH).parentFile?.mkdirs()
            java.io.File(PC_MAC_PATH).writeText("deployed for $mac")
            Log.d(TAG, "pc mac saved: $mac ✅")
        } catch (e: Exception) {
            Log.e(TAG, "saveMac failed: ${e.message}")
        }
    }

    // function:writeLastConnectedTime — overwrites /data/admin/Configurations/Main/LastConnectedTime.txt
    // with current epoch ms on every hotspot client connect OR disconnect. calls: File.writeText.
    private fun writeLastConnectedTime() {
        try {
            val f = java.io.File("/data/admin/Configurations/Main/LastConnectedTime.txt")
            f.parentFile?.mkdirs()
            val now = System.currentTimeMillis()
            f.writeText(now.toString())
            LogStore.push("📝 LastConnectedTime = $now")
        } catch (e: Throwable) {
            LogStore.push("💀 writeLastConnectedTime failed: ${e.message}")
        }
    }

    // function:writeReceiverMac — writes a single plain mac string into
    // /data/admin/LocalBlaster/receiver.txt so LocalBlaster.cc's
    // START_D_WLAN/START_D_AP auto-start can read it. calls: File.writeText.
    fun writeReceiverMac(mac: String) {
        try {
            java.io.File(RECEIVER_MAC_PATH).parentFile?.mkdirs()
            java.io.File(RECEIVER_MAC_PATH).writeText(mac)
            Log.d(TAG, "receiver mac written: $mac 📝")
        } catch (e: Exception) {
            Log.e(TAG, "writeReceiverMac failed: ${e.message}")
        }
    }

    

    // function:getHotspotBand — returns hotspot band int (2=2.4GHz, 5=5GHz)
    // based on current WiFi state. connected 2.4GHz → 2, else → 5.
    // calls: WifiManager.getConnectionInfo, WifiInfo.getFrequency.
    private fun getHotspotBand(ctx: Context): Int {
        return try {
            val wm = ctx.getSystemService(android.net.wifi.WifiManager::class.java)
            val info = wm.connectionInfo
            if (info == null) return 5
            val freq = info.frequency
            if (freq in 2400..2500) 2 else 5
        } catch (e: Exception) {
            5
        }
    }

    // function:startHot — boss hotspot starter. no args = reuse current ssid/pass + auto band from current wifi; args = use them. calls: getHotspotBand, Shell.cmd.
    fun startHot(ssid: String? = null, password: String? = null, band: Int? = null) {
        Thread {
            val ctx = EngineBrain.appContext
            val realBand = band ?: (if (ctx != null) getHotspotBand(ctx) else 5)
            var realSsid = ssid
            var realPass = password
            if (realSsid == null || realPass == null) {
                if (ctx != null) {
                    try {
                        val wm = ctx.getSystemService(android.net.wifi.WifiManager::class.java)
                        val getConfigMethod = android.net.wifi.WifiManager::class.java.getDeclaredMethod("getSoftApConfiguration")
                        getConfigMethod.isAccessible = true
                        val config = getConfigMethod.invoke(wm)
                        val configClass = Class.forName("android.net.wifi.SoftApConfiguration")
                        if (realSsid == null) realSsid = configClass.getMethod("getSsid").invoke(config) as? String ?: ""
                        if (realPass == null) realPass = configClass.getMethod("getPassphrase").invoke(config) as? String ?: ""
                    } catch (e: Exception) {
                        Log.e(TAG, "startHot read config failed: ${e.message}")
                    }
                }
                if (realSsid == null) realSsid = ""
                if (realPass == null) realPass = ""
            }
            Shell.cmd("cmd wifi stop-softap", "cmd tether stop wifi").exec()
            Thread.sleep(500)
            Shell.cmd("cmd wifi start-softap \"$realSsid\" wpa2 $realPass -b $realBand").exec()
            Log.d(TAG, "hotspot started on ${if (realBand == 2) "2.4GHz" else "5GHz"} — ssid=$realSsid 🔥")
        }.start()
    }

    // function:startHotspot — legacy wrapper, ignores args, just calls startHot with no args. calls: startHot.
    fun startHotspot(ssid: String, password: String) {
        startHot()
    }

    // function:stopHotspot — stops hotspot via root shell.
    // calls: Shell.cmd.
    fun stopHotspot() {
        Thread {
            Shell.cmd("cmd wifi stop-softap", "cmd tether stop wifi").exec()
            Log.d(TAG, "hotspot stopped 📴")
        }.start()
    }

    // function:conditional — turns hotspot on, waits 60s for a device. returns "connected"
    // if device appears, "failed" if nobody connects in time. calls: toggle, getConnected.
    fun conditional(ctx: Context): String {
        if (!isHotspotOn(ctx)) {
            toggle(ctx) // turn hotspot ON 📡
        }
        val latch = java.util.concurrent.CountDownLatch(1)
        val handshake = { latch.countDown() }
        onClientHandshakes.add(handshake) // Queue it up! 🤝
        
        val shook = latch.await(60, java.util.concurrent.TimeUnit.SECONDS)
        onClientHandshakes.remove(handshake) // Cleanup 🧹
        if (shook) {
            Log.d(TAG, "conditional: device connected ✅")
            return "connected"
        }
        Log.d(TAG, "conditional: nobody connected in 60s ❌")
        return "failed"
    }

    // function:toggle — flips hotspot on/off, no config change. if on -> stops it, if off ->
    // starts it with whatever config is already saved. returns final state. calls: Shell.cmd.
    fun toggle(ctx: Context): Boolean {
        val isOn = isHotspotOn(ctx)
        if (isOn) {
            Shell.cmd("cmd wifi stop-softap", "cmd tether stop wifi").exec()
        } else {
            startHot()
            EngineBrain.postLogUpdate("🔥 Hotspot ON request sent")
        }
        return !isOn
    }

    // function:randomize — stops hotspot, generates a random SSID + derives password from
    // masterPasswordHash+ssid+salt, applies via SoftApConfiguration, then starts hotspot.
    // calls: Shell.cmd.
    fun randomize(masterPasswordHash: String) {
        val ctx = EngineBrain.appContext ?: throw Exception("no app context")
        val band = getHotspotBand(ctx)
        Shell.cmd("cmd wifi stop-softap", "cmd tether stop wifi").exec()
        Thread.sleep(500)
        val randomBytes = SecureRandom().let { rnd -> ByteArray(4).also { rnd.nextBytes(it) } }
        val ssid = "Admin-" + randomBytes.joinToString("") { "%02x".format(it) }.uppercase()
        val md = MessageDigest.getInstance("SHA-256")
        val passHashBytes = md.digest((masterPasswordHash + ssid + "pass_salt").toByteArray())
        val passHex = passHashBytes.joinToString("") { "%02x".format(it) }
        val password = passHex.substring(0, 8).uppercase()
        val builderClass = Class.forName("android.net.wifi.SoftApConfiguration\$Builder")
        val builder = builderClass.getDeclaredConstructor().newInstance()
        builderClass.getMethod("setSsid", String::class.java).invoke(builder, ssid)
        builderClass.getMethod("setPassphrase", String::class.java, Int::class.java).invoke(builder, password, 2)
        builderClass.getMethod("setBand", Int::class.java).invoke(builder, if (band == 2) 1 else 2)
        val config = builderClass.getMethod("build").invoke(builder)
        val wifiManager = ctx.getSystemService(android.net.wifi.WifiManager::class.java)
        val setConfigMethod = android.net.wifi.WifiManager::class.java.getDeclaredMethod("setSoftApConfiguration", Class.forName("android.net.wifi.SoftApConfiguration"))
        setConfigMethod.isAccessible = true
        setConfigMethod.invoke(wifiManager, config)
        startHot(ssid, password, band)
        Log.d(TAG, "hotspot randomized on ${if (band == 2) "2.4GHz" else "5GHz"} — ssid=$ssid 🎲")
        EngineBrain.postLogUpdate("🎲 Hotspot randomized (${if (band == 2) "2.4GHz" else "5GHz"}) — ssid: $ssid pass: $password")
    }


}