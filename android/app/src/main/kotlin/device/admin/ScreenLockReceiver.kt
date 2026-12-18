// ScreenLockReceiver.kt — BroadcastReceiver for screen lock + unlock events.
// SCREEN_OFF → cm:AC|AA:LA|[locked] + SCREEN_LOCKED to TouchServer socket.
// SCREEN_ON  → cm:AC|AA:LA|[unlocked] + SCREEN_UNLOCKED to TouchServer socket.
// Any other action is logged to LogStore only, no signal sent.
// Sends via DaemonSocket + TouchServer both on detached threads, onReceive never blocks.
// Registration is NOT done here — this file only defines the receiver. 🔒
package device.admin

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent

// class:ScreenLockReceiver — receives SCREEN_OFF + SCREEN_ON, pushes cm:AC to PC and SCREEN_LOCKED/UNLOCKED to TouchServer.
class ScreenLockReceiver : BroadcastReceiver() {

    // function:onReceive — fires detached threads for TouchServer + PC per action, else logs. calls: notifyTouchServerLockState, sendSignal, LogStore.push.
    override fun onReceive(context: Context, intent: Intent) {
        when (intent.action) {
            Intent.ACTION_SCREEN_OFF -> {
                notifyTouchServerLockState("SCREEN_LOCKED")
                sendSignal("locked")
            }
            Intent.ACTION_SCREEN_ON -> {
                notifyTouchServerLockState("SCREEN_UNLOCKED")
                sendSignal("unlocked")
            }
            else -> LogStore.push("🔒 ScreenLockReceiver: ignored action ${intent.action}")
        }
    }

    // function:sendSignal — spawns a thread that blasts cm:AC|AA:LA|[state] via DaemonSocket. calls: DaemonSocket.sendMessage.
    fun sendSignal(state: String) {
        Thread {
            DaemonSocket.sendMessage("cm:AC|AA:LA|[$state]")
        }.start()
    }

    // function:notifyTouchServerLockState — fire-and-forget: pipes one line into TouchServer's command socket with no reply read. calls: Shell.cmd.
    private fun notifyTouchServerLockState(cmd: String) {
        Thread {
            Shell.cmd("printf '$cmd\\n' | nc -U /data/admin/TouchServer/command >/dev/null 2>&1 &").exec()
        }.start()
    }
}