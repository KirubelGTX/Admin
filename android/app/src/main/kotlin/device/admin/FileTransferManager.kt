// FileTransferManager.kt — owns the fo protocol file sending flow (v1 simple).
// Sends a plain fo signal with android+windows paths, waits for fo:ac,
// then blasts file in raw custom bit packets. Size+hash check comes later.
// calls: sendToDaemon, MainActivity.execAs
package device.admin

import android.util.Log
import java.io.File
import device.admin.AvalancheEngine


// object:FileTransferManager — singleton that owns the full file send lifecycle.
// calls: sendToDaemon, onAcReceived, sendFile.
object FileTransferManager {

    private const val TAG = "FileTransferManager"

    // var:pendingSrc — source file path on phone, set before fo:rq is sent.
    private var pendingSrc: String? = null
    // var:pendingDst — destination path on PC, set before fo:rq is sent.
    private var pendingDst: String? = null
    // var:sendToDaemon — injected function to blast raw strings to PC via daemon.
    @Volatile
    private var sendToDaemon: ((String) -> Unit)? = null
    // var:isSending — true while daemon is streaming a file, guards onDaemonFinished from false triggers.
    private var isSending = false

    // var:snaMode — "normal" or "waiting". flips to "waiting" right after we send an FL:SNA request, back to "normal" once the accepted/rejected reply is handled.
    @Volatile private var snaMode = "normal"
    // var:snaPhonePath / snaPcPath — paths for the current SNA send, set when Dart starts one.
    private var snaPhonePath: String? = null
    private var snaPcPath: String? = null

    // function:startSnaSend — called from Dart when user picks a file to send phone→pc. sends the FL:SNA request and flips mode to waiting. calls: sendToDaemon.
    fun startSnaSend(phonePath: String, pcPath: String) {
        snaPhonePath = phonePath
        snaPcPath = pcPath
        snaMode = "waiting"
        sendToDaemon?.invoke("FL:SNA|AA:LA|[$phonePath]:[$pcPath]")
        Log.d(TAG, "FL:SNA sent → phone=$phonePath pc=$pcPath, mode=waiting")
    }

    // function:onSnaReceived — called by ProtocolManager whenever an FL:SNA line comes in. handles accepted/rejected replies by mode, or a fresh incoming request. calls: sendToDaemon, DaemonSocket.
    fun onSnaReceived(payload: String) {
        if (payload == "accepted" || payload == "rejected") {
            if (snaMode != "waiting") {
                LogStore.push("FL:SNA|LA:AA|$payload")
                return
            }
            if (payload == "rejected") {
                LogStore.push("got rejected")
                snaMode = "normal"
                return
            }
            Thread {
                LogStore.push("got accepted")
                Thread.sleep(600)
                DaemonSocket.sendCommand("FILE_U")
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
                    Log.d(TAG, "❌ FL:SNA — daemon never asked for path")
                    snaMode = "normal"
                    return@Thread
                }
                DaemonSocket.sendCommand("[$snaPhonePath]:[$snaPcPath]")
                Log.d(TAG, "✅ FL:SNA done — phone=$snaPhonePath pc=$snaPcPath")
                snaMode = "normal"
            }.start()
            return
        }
        // real incoming request from PC — not something we handle yet in this direction
        Log.d(TAG, "FL:SNA incoming request payload received, not yet handled: $payload")
    }

    // var:sncaMode — "normal" or "waiting", separate from snaMode so SNA and SNCA never clash.
    @Volatile private var sncaMode = "normal"
    // var:sncaPaths / sncaPcPath — paths for the current SNCA send, set when Dart starts one.
    private var sncaPaths: List<String> = emptyList()
    private var sncaPcPath: String? = null

    // function:startSncaSend — called from Dart when user picks multiple items (or a folder) to send phone→pc. sends the FL:SNCA request and flips mode to waiting. calls: sendToDaemon.
    fun startSncaSend(paths: List<String>, pcPath: String) {
        sncaPaths = paths
        sncaPcPath = pcPath
        sncaMode = "waiting"
        val itemsPart = paths.joinToString(":")
        sendToDaemon?.invoke("FL:SNCA|AA:LA|[${paths.size}:$itemsPart:$pcPath/compact.zip]")
        Log.d(TAG, "FL:SNCA sent → ${paths.size} items, pc=$pcPath, mode=waiting")
    }

    // function:onSncaReceived — called by ProtocolManager whenever an FL:SNCA line comes in. handles accepted/rejected replies by mode. calls: DaemonSocket.
    fun onSncaReceived(payload: String) {
        if (payload != "accepted" && payload != "rejected") {
            LogStore.push("bad payload \"$payload\"")
            return
        }
        if (sncaMode != "waiting") {
            LogStore.push("not waiting mode")
            return
        }
        if (payload == "rejected") {
            LogStore.push("got rejected")
            sncaMode = "normal"
            return
        }
        LogStore.push("got accepted on SNCA")
        Thread {
            Thread.sleep(500)
            // zip all selected paths into compact.zip — same logic RCC uses 📦
            val tempDir = java.io.File("/data/admin/.temp")
            if (!tempDir.exists()) tempDir.mkdirs()
            val zipFile = java.io.File("/data/admin/.temp/compact.zip")
            if (zipFile.exists()) zipFile.delete()
            try {
                val zos = java.util.zip.ZipOutputStream(java.io.BufferedOutputStream(java.io.FileOutputStream(zipFile)))
                for (path in sncaPaths) {
                    val f = File(path)
                    if (!f.exists()) continue
                    if (f.isDirectory) {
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
                Log.e(TAG, "❌ SNCA zip failed: ${e.message}")
                sncaMode = "normal"
                return@Thread
            }
            val pathPromptCompleter = java.util.concurrent.CompletableFuture<Boolean>()
            var promptListener: ((String) -> Unit)? = null
            promptListener = { line ->
                if (line.contains("enter path") && !pathPromptCompleter.isDone) {
                    pathPromptCompleter.complete(true)
                    LogStore.removeListener(promptListener!!)
                }
            }
            LogStore.addListener(promptListener)
            DaemonSocket.sendCommand("FILE_U")
            val gotPrompt = try {
                pathPromptCompleter.get(5, java.util.concurrent.TimeUnit.SECONDS)
            } catch (e: Exception) { false }
            if (!gotPrompt) {
                Log.d(TAG, "❌ FL:SNCA — daemon never asked for path")
                sncaMode = "normal"
                return@Thread
            }
            val sncaPathCmd = "[/data/admin/.temp/compact.zip]:[$sncaPcPath/compact.zip]"
            LogStore.push("sending to daemon: $sncaPathCmd")
            DaemonSocket.sendCommand(sncaPathCmd)
            Log.d(TAG, "✅ FL:SNCA sent — zipped ${sncaPaths.size} items → pc=$sncaPcPath, waiting for FILETRANSUC")
            // wait for FILETRANSUC then delete compact.zip 🗑️
            var sncaDoneListener: ((String) -> Unit)? = null
            sncaDoneListener = { line ->
                if (line.contains("FILETRANSUC")) {
                    LogStore.removeListener(sncaDoneListener!!)
                    java.io.File("/data/admin/.temp/compact.zip").delete()
                    LogStore.push("done")
                    Log.d(TAG, "🗑️ SNCA compact.zip deleted")
                }
            }
            LogStore.addListener(sncaDoneListener)
            sncaMode = "normal"
        }.start()
    }

    // var:rccaMode — "normal" or "waiting", separate mode-tracker for RCCA (phone pulls from PC).
    @Volatile private var rccaMode = "normal"
    // var:rccaPhoneDst — full phone destination path (ends in /compact.zip) for the current RCCA pull.
    private var rccaPhoneDst: String? = null

    // function:startRccaSend — called from Dart when user picks PC files/folders to pull to phone. sends the FL:RCCA request and flips mode to waiting. calls: sendToDaemon.
    fun startRccaSend(paths: List<String>, phoneDst: String) {
        rccaPhoneDst = phoneDst
        rccaMode = "waiting"
        val itemsPart = paths.joinToString(":")
        sendToDaemon?.invoke("FL:RCCA|AA:LA|[${paths.size}:$itemsPart:$phoneDst]")
        Log.d(TAG, "FL:RCCA sent → ${paths.size} items, phoneDst=$phoneDst, mode=waiting")
    }

    // function:onRccaReceived — called by ProtocolManager whenever an FL:RCCA line comes in. handles accepted/rejected by mode, sends FILE_D, waits for FILETRANSUC, extracts compact.zip, deletes it. calls: DaemonSocket.
    fun onRccaReceived(payload: String) {
        if (payload != "accepted" && payload != "rejected") {
            LogStore.push("bad payload \"$payload\"")
            return
        }
        if (rccaMode != "waiting") {
            LogStore.push("not on waiting mode")
            return
        }
        if (payload == "rejected") {
            LogStore.push("got rejected")
            rccaMode = "normal"
            return
        }
        LogStore.push("got accepted")
        Thread {
            Thread.sleep(500)
            DaemonSocket.sendCommand("FILE_D")
            var rccaDoneListener: ((String) -> Unit)? = null
            rccaDoneListener = { line ->
                if (line.contains("FILETRANSUC")) {
                    LogStore.removeListener(rccaDoneListener!!)
                    Thread {
                        try {
                            val zipFile = java.io.File(rccaPhoneDst!!)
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
                            zipFile.delete()
                            LogStore.push("done")
                            Log.d(TAG, "✅ RCCA extracted + compact.zip deleted")
                        } catch (e: Exception) {
                            Log.e(TAG, "❌ RCCA extract failed: ${e.message}")
                        }
                    }.start()
                }
            }
            LogStore.addListener(rccaDoneListener)
            rccaMode = "normal"
        }.start()
    }

    // function:init — injects the sendToDaemon function from EngineBrain. calls: nothing.
    fun init(sender: (String) -> Unit) {
        sendToDaemon = sender
    }

    // function:requestSend — stores paths, fires simple fo signal to PC with both paths. calls: sendToDaemon.
    fun requestSend(src: String, dst: String) {
        pendingSrc = src
        pendingDst = dst
        sendToDaemon?.invoke("fo|aa:wa|slight|android.$src:windows.$dst")
        Log.d(TAG, "fo sent → android.$src windows.$dst")
    }

    // function:onAcReceived — called by ProtocolManager when fo:ac arrives from PC. triggers LocalBlaster strict mode. calls: none directly, writes to daemon FileWatcher trigger.
    fun onAcReceived() {
        val src = pendingSrc ?: run { Log.e(TAG, "ac received but no pending src!"); return }
        isSending = true
        Thread {
            Shell.cmd(
                "echo 'fo:$src' > /data/admin/LocalBlaster/message.txt",
                "rm -f /data/admin/LocalBlaster/FileWatcher.txt"
            ).exec()
        }.start()
        EngineBrain.postLogUpdate("📦 Starting file send: $src")
    }

    // function:onDaemonError — called when LocalBlaster reports a send failure via fo:err. resets isSending flag. calls: nothing.
    fun onDaemonError() {
        isSending = false
    }

    // function:onDaemonFinished — called when LocalBlaster signals it's done via FileWatcher. PC already has the hash from fo:rq, so just reset state and log. calls: nothing.
    fun onDaemonFinished() {
        if (!isSending) {
            Log.d(TAG, "finish signal ignored — not currently sending")
            return
        }
        EngineBrain.postLogUpdate("✅ File send complete!")
        isSending = false
    }
}