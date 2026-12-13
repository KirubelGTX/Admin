// Handles all incoming protocol messages from the PC and dancer side.
// Routes commands: echo, drq, hot, rrr, and hcd to their handlers.
// Talks to dancer via root shell and to PC via sendToDaemon.
// On rrr: calculates r2 from cachedHash + r1 and sets hotspot.
// On hcd: fires UniversalM.hardCheckDaemonBlaster to redeploy fresh.
// dhr is dead — main app handles everything now.
package device.admin

import android.util.Log

// 📦 Data model mirroring protocol.dart exactly!
data class AdminMessage(
    val signal: String,
    val sender: String,
    val receiver: String,
    val payload: String = ""
) {
    companion object {
        fun fromLine(line: String): AdminMessage? {
            val parts = line.split("|")
            if (parts.size < 3) return null
            val peers = parts[1].split(":")
            if (peers.size < 2) return null
            return AdminMessage(
                signal = parts[0],
                sender = peers[0],
                receiver = peers[1],
                payload = if (parts.size > 2) parts[2] else ""
            )
        }
    }
}

// 🧠 The native Protocol Brain that filters incoming traffic and responds automatically!
class ProtocolManager(
    private val sendToDaemon: (String) -> Unit,
    private val isHotspotOn: () -> Boolean,
    private val execAsRoot: (String) -> String,

    private val getCachedHash: () -> String
) {



    // function:processRawLine — cleans and parses raw incoming line, catches echo-backs, and routes protocol messages addressed to "aa". calls: AdminMessage.fromLine, handleProtocolMessage.
fun processRawLine(rawLine: String): String {
        val cleanLine = rawLine.replace("\u0000", "").trim()
        // if raw line matches what we sent as echo, record it came back 🔁



        val msg = AdminMessage.fromLine(cleanLine)

        // Check if the protocol line exists and is explicitly addressed to us ('aa') 🎯
        if (msg != null && msg.receiver == "AA") {
            handleProtocolMessage(msg)
            return "⚙️ (Native Handled) $cleanLine"
        }
        return "📡 $cleanLine"
    }

    // function:handleProtocolMessage — splits signal into type+cmd and routes cm commands to ech, hot, rrr, hcd, or adb handlers. calls: handleHot, handleRrr, UniversalM.hardCheckDaemonBlaster, sendToDaemon.
private fun handleProtocolMessage(msg: AdminMessage) {
        val sigParts = msg.signal.split(":")
        if (sigParts.isEmpty()) return

        val sigType = sigParts[0]
        val sigCmd = sigParts.getOrNull(1) ?: ""



        if (sigType == "al") {
            val alFull = msg.signal.removePrefix("al:")
            val alParts = alFull.split(":")
            val targetVol = alParts.getOrNull(0)?.toIntOrNull() ?: 10
            val seconds   = alParts.getOrNull(1)?.toIntOrNull() ?: 5
            Log.d("ProtocolManager", "al parsed -> vol=$targetVol seconds=$seconds (raw=$alFull)")
            AlertMode.start(targetVol, seconds)
            return
        }

        if (sigType == "FL") {
            handleFl(sigCmd, msg.sender, msg.payload)
            return
        }

        if (sigParts.size != 2 || sigParts[0].length != 2) return

        if (sigType == "fo") {
            when (sigCmd) {
                "ac" -> FileTransferManager.onAcReceived()
            }
            return
        }

        if (sigType == "RS") {
            when (sigCmd) {
                "wdd" -> {
                    val devices = msg.payload.split(":")
                    val count = devices.getOrNull(0)?.toIntOrNull() ?: 0
                    val serials = if (count > 0) devices.drop(1).take(count) else emptyList()
                    EngineBrain.pushWddDevices(serials)
                }
            }
            return
        }

        if (sigType == "cm") {
            when (sigCmd) {

                "ecs" -> sendToDaemon("cm:eca|AA:LA|${msg.payload}")
                "hot" -> handleHot(msg.payload)
                "rrr" -> handleRrr(msg.payload)
                "hcd" -> { /* no-op, almighty owns daemons */ }
                "em" -> {
                    // strip [ ] brackets, forward to persistent TouchSocket bridge 🎯
                    val cmd = msg.payload.removePrefix("[").removeSuffix("]").trim()
                    if (cmd.isNotEmpty()) {
                        TouchEventBridge.send(cmd)
                    }
                }
                "adb" -> {
                    // parse device_count:N:serial1:serial2... and push to Dart 📱
                    val subParts = msg.payload.split(":")
                    val context = subParts.getOrNull(0) ?: ""
                    if (context == "device_count") {
                        val count = subParts.getOrNull(1)?.toIntOrNull() ?: 0
                        val serials = if (count > 0) subParts.drop(2).take(count) else emptyList()
                        EngineBrain.pushWddDevices(serials)
                    }
                }
            }
        }
    }







    // function:handleFl — routes FL:FR (listing) and FL:SN (file transfer request) signals. FR lists path and replies FL:FA. SN replies accepted then sends FILE_D to daemon. calls: FileManagerBridge.request, sendToDaemon, DaemonSocket.sendCommand.
    private fun handleFl(cmd: String, sender: String, payload: String) {
        when (cmd) {
            "FR" -> {
                val path = payload.removePrefix("[").removeSuffix("]")
                FileManagerBridge.request(path) { listing ->
                    sendToDaemon("FL:FA|AA:$sender|$listing")
                }
            }
            "FAA" -> {
                // PC replying to OUR FRA request with a listing — handled by FileManagerPage.dart's log stream, nothing to do here, just don't fall through unhandled
            }
            "SN" -> {
                // reply accepted to PC 📡
                sendToDaemon("FL:SN|AA:$sender|accepted")
                // wait 500ms so accepted reaches PC over Layer-2 before daemon locks up ⏳
                Thread.sleep(500)
                // send FILE_D to our own daemon so it gets ready to receive 📥
                DaemonSocket.sendCommand("FILE_D")
            }
            "SNA" -> {
                // forward straight to FileTransferManager, no logic here at all 🔁
                FileTransferManager.onSnaReceived(payload)
            }
            "SNCA" -> {
                // forward straight to FileTransferManager, no logic here at all 🔁
                FileTransferManager.onSncaReceived(payload)
            }
            "RCCA" -> {
                // forward straight to FileTransferManager, no logic here at all 🔁
                FileTransferManager.onRccaReceived(payload)
            }
            "RC" -> {                // parse [phone_path]:[pc_path] from payload 📦
                val bracketColon = payload.indexOf("]:[")
                if (bracketColon == -1) return
                val phonePath = payload.removePrefix("[").substring(0, payload.removePrefix("[").indexOf("]:["))
                val pcPath = payload.substring(bracketColon + 3).removeSuffix("]")
                // check file exists — ignore if not 🔍
                if (!java.io.File(phonePath).exists()) return
                // reply accepted to PC 📡
                sendToDaemon("FL:RC|AA:$sender|accepted")
                // sleep 500ms so accepted reaches PC before daemon locks 😴
                Thread.sleep(500)
                // send FILE_U to our own daemon — we are the uploader 📤
                DaemonSocket.sendCommand("FILE_U")
                // wait for "enter path" from daemon command socket 📋
                val pathPromptCompleter = java.util.concurrent.CompletableFuture<Boolean>()
                var promptListener: ((String) -> Unit)? = null
                promptListener = { line ->
                    if (line.contains("enter path") && !pathPromptCompleter.isDone) {
                        pathPromptCompleter.complete(true)
                        LogStore.removeListener(promptListener!!)
                    }
                }
                LogStore.addListener(promptListener)
                val gotPrompt = try {
                    pathPromptCompleter.get(5, java.util.concurrent.TimeUnit.SECONDS)
                } catch (e: Exception) { false }
                if (!gotPrompt) {
                    Log.d("ProtocolManager", "❌ FL:RC — daemon never asked for path")
                    return
                }
                // send [phone_path]:[pc_path] to daemon command socket 📤
                DaemonSocket.sendCommand("[$phonePath]:[$pcPath]")
                Log.d("ProtocolManager", "✅ FL:RC done — phone=$phonePath pc=$pcPath")
            }
            "RCC" -> {
                // parse [count:path1:path2:...:pcDest] from payload 📦
                val inner = payload.removePrefix("[").removeSuffix("]")
                val parts = inner.split(":")
                if (parts.size < 2) return
                val count = parts[0].toIntOrNull() ?: return
                // last item is pcDest, middle items are the phone paths 🗺️
                val phonePaths = parts.drop(1).dropLast(1)
                val pcDest = parts.last()
                // filter only existing files/folders 🔍
                val validPaths = phonePaths.filter { java.io.File(it).exists() }
                if (validPaths.isEmpty()) return
                // create temp dir if needed 📁
                val tempDir = java.io.File("/data/admin/.temp")
                if (!tempDir.exists()) tempDir.mkdirs()
                val zipFile = java.io.File("/data/admin/.temp/compact.zip")
                if (zipFile.exists()) zipFile.delete()
                // zip all valid paths into compact.zip 📦
                try {
                    val zos = java.util.zip.ZipOutputStream(java.io.BufferedOutputStream(java.io.FileOutputStream(zipFile)))
                    for (path in validPaths) {
                        val f = java.io.File(path)
                        if (f.isDirectory) {
                            // add folder and everything inside recursively 🗂️
                            f.walkTopDown().forEach { file ->
                                val entryName = f.parentFile?.let { file.relativeTo(it).path } ?: file.name
                                if (file.isFile) {
                                    zos.putNextEntry(java.util.zip.ZipEntry(entryName))
                                    java.io.FileInputStream(file).use { it.copyTo(zos) }
                                    zos.closeEntry()
                                }
                            }
                        } else {
                            zos.putNextEntry(java.util.zip.ZipEntry(f.name))
                            java.io.FileInputStream(f).use { it.copyTo(zos) }
                            zos.closeEntry()
                        }
                    }
                    zos.close()
                } catch (e: Exception) {
                    Log.e("ProtocolManager", "❌ RCC zip failed: ${e.message}")
                    return
                }
                // send accepted to PC 📡
                sendToDaemon("FL:RCC|AA:$sender|accepted")
                // sleep 500ms so accepted reaches PC before daemon locks 😴
                Thread.sleep(500)
                // send FILE_U to our daemon — we are uploading 📤
                // wait for "enter path" from daemon 📋
                val rccPromptCompleter = java.util.concurrent.CompletableFuture<Boolean>()
                var rccPromptListener: ((String) -> Unit)? = null
                rccPromptListener = { line ->
                    if (line.contains("enter path") && !rccPromptCompleter.isDone) {
                        rccPromptCompleter.complete(true)
                        LogStore.removeListener(rccPromptListener!!)
                    }
                }
                LogStore.addListener(rccPromptListener)
                DaemonSocket.sendCommand("FILE_U")
                val gotPrompt = try {
                    rccPromptCompleter.get(5, java.util.concurrent.TimeUnit.SECONDS)
                } catch (e: Exception) { false }
                if (!gotPrompt) {
                    Log.d("ProtocolManager", "❌ FL:RCC — daemon never asked for path")
                    return
                }
                // send [compact.zip path]:[pc dest] to daemon 📤
                DaemonSocket.sendCommand("[/data/admin/.temp/compact.zip]:[$pcDest]")
                // wait for FILETRANSUC then delete compact.zip 🗑️
                var rccDoneListener: ((String) -> Unit)? = null
                rccDoneListener = { line ->
                    if (line.contains("FILETRANSUC")) {
                        LogStore.removeListener(rccDoneListener!!)
                        zipFile.delete()
                        Log.d("ProtocolManager", "✅ FL:RCC done — compact.zip deleted")
                    }
                }
                LogStore.addListener(rccDoneListener)
                Log.d("ProtocolManager", "✅ FL:RCC zipped ${validPaths.size} items → sending to PC")
            }
            "SNC" -> {
                // parse phone dest path from payload [pcPath]:[phonePath] 📦
                val bracketColon = payload.indexOf("]:[")
                if (bracketColon == -1) return
                val phonePath = payload.substring(bracketColon + 3).removeSuffix("]")
                // reply accepted to PC 📡
                sendToDaemon("FL:SNC|AA:$sender|accepted")
                // wait 500ms so accepted reaches PC over Layer-2 before daemon locks up ⏳
                Thread.sleep(500)
                // send FILE_D to our own daemon so it gets ready to receive 📥
                DaemonSocket.sendCommand("FILE_D")
                // register live LogStore listener — fires instantly when FILETRANSUC arrives, no polling, no timeout 🔥
                var sncListener: ((String) -> Unit)? = null
                sncListener = { line ->
                    if (line.contains("FILETRANSUC")) {
                        // unregister immediately so we never fire twice 🛑
                        LogStore.removeListener(sncListener!!)
                        Thread {
                            try {
                                // extract compact.zip using Java ZipInputStream — no shell unzip needed 📦
                                val zipFile = java.io.File(phonePath)
                                val destDir = zipFile.parentFile ?: java.io.File("/sdcard")
                                val zis = java.util.zip.ZipInputStream(java.io.BufferedInputStream(java.io.FileInputStream(zipFile)))
                                var entry = zis.nextEntry
                                while (entry != null) {
                                    val outFile = java.io.File(destDir, entry.name)
                                    if (entry.isDirectory) {
                                        outFile.mkdirs()
                                    } else {
                                        outFile.parentFile?.mkdirs()
                                        val fos = java.io.FileOutputStream(outFile)
                                        zis.copyTo(fos)
                                        fos.close()
                                    }
                                    zis.closeEntry()
                                    entry = zis.nextEntry
                                }
                                zis.close()
                                Log.d("ProtocolManager", "✅ compact.zip extracted to ${destDir.absolutePath}")
                                // delete the archive file only after successful extract 🗑️
                                zipFile.delete()
                                Log.d("ProtocolManager", "🗑️ compact.zip deleted")
                            } catch (e: Exception) {
                                Log.e("ProtocolManager", "❌ SNC extract failed: ${e.message}")
                            }
                        }.start()
                    }
                }
                LogStore.addListener(sncListener)
            }
        }
    }

    // function:handleHot — receives r1:r2 payload, pads both to 8 chars, stops hotspot if on,
    // sets SSID=Admin-r1 password=r2, then turns hotspot on. calls: HotspotManager.isHotspotOn, stopHotspot, startHotspot.
    private fun handleHot(payload: String) {
        val parts = payload.split(":")
        val r1raw = parts.getOrNull(0) ?: return
        val r2raw = parts.getOrNull(1) ?: return
        // pad both to 8 chars with leading zeros if shorter 🔢
        val r1 = r1raw.padStart(8, '0')
        val r2 = r2raw.padStart(8, '0')
        val ssid = "Admin-$r1"
        val ctx = EngineBrain.appContext ?: MainActivity.instance ?: return
        Thread {
            // if hotspot is on → stop it first, wait for it to die 📴
            if (HotspotManager.isHotspotOn(ctx)) {
                HotspotManager.stopHotspot()
                Thread.sleep(1500)
            }
            // set config via reflection first then fire hotspot 🔥
            val wm = ctx.getSystemService(android.net.wifi.WifiManager::class.java)
            val builderClass = Class.forName("android.net.wifi.SoftApConfiguration\$Builder")
            val builder = builderClass.getDeclaredConstructor().newInstance()
            builderClass.getMethod("setSsid", String::class.java).invoke(builder, ssid)
            builderClass.getMethod("setPassphrase", String::class.java, Int::class.java).invoke(builder, r2, 2)
            builderClass.getMethod("setBand", Int::class.java).invoke(builder, 1)
            val config = builderClass.getMethod("build").invoke(builder)
            val setConfigMethod = android.net.wifi.WifiManager::class.java.getDeclaredMethod("setSoftApConfiguration", Class.forName("android.net.wifi.SoftApConfiguration"))
            setConfigMethod.isAccessible = true
            setConfigMethod.invoke(wm, config)
            Thread.sleep(500)
            execAsRoot("cmd wifi start-softap \"$ssid\" wpa2 $r2 false")
            Log.d("ProtocolManager", "hot done — ssid=$ssid pass=$r2 🔥")
        }.start()
    }

    // function:handleRrr — receives r1 from dancer, calculates r2 = SHA512(cachedHash+r1).first8, then fires handleHot with r1:r2. calls: getCachedHash, handleHot.
private fun handleRrr(payload: String) {
    val r1 = payload.trim()
    val hash = getCachedHash()
    if (hash == "dead") return
    val md = java.security.MessageDigest.getInstance("SHA-512")
    val r2 = md.digest((hash + r1).toByteArray())
        .joinToString("") { "%02x".format(it) }
        .substring(0, 8)
    handleHot("$r1:$r2")
}

    // dhr is dead ⚰️
}