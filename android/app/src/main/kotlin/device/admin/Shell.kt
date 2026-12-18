// Shell.kt — drop-in replacement for libsu's Shell.cmd API over /data/admin/almighty/su.
// cmd(...).exec() joins args with " && ", returns stdout lines, err empty, code always 0.
// submit() runs on a bg thread and calls back on main.
// stream(cmd, onLine, onDone) streams output line by line on its own bg thread. 🐚
package device.admin

object Shell {
    init {
        System.load("/data/admin/lib64/libshell.so")
    }

    // function:init — callable door so EngineBrain can touch Shell first; lib load happens in the init block above. calls: nothing.
    fun init() {}

    // external:nativeSendCmd — sends "CMD <joined>" to almighty, returns raw stdout.
    private external fun nativeSendCmd(joined: String): String

    // external:nativeSendCmdRaw — sends a raw line to almighty (no "CMD " prefix),
    // returns first reply line. used for START/STOP/RESTART and future commands.
    private external fun nativeSendCmdRaw(line: String): String

    // var:enableVerboseLogging — libsu compatibility no-op.
    var enableVerboseLogging: Boolean = false

    // function:cmd — join args with " && ", wrap in Command. calls: nothing.
    fun cmd(vararg commands: String): Command = Command(commands.joinToString(" && "))

    // function:start — build a raw "START <name>" line to almighty. calls: nothing.
    fun start(name: String): RawCommand = RawCommand("START $name")

    // function:stop — build a raw "STOP <name>" line to almighty. calls: nothing.
    fun stop(name: String): RawCommand = RawCommand("STOP $name")

    // function:restart — build a raw "RESTART <name>" line to almighty. calls: nothing.
    fun restart(name: String): RawCommand = RawCommand("RESTART $name")

    // function:raw — build a RawCommand from any line, escape hatch for future commands. calls: nothing.
    fun raw(line: String): RawCommand = RawCommand(line)

    // external:nativeStream — runs "CMD <joined>" on its own socket, no timeout, calls cb once per output line.
    private external fun nativeStream(joined: String, cb: (String) -> Unit)

    // function:stream — runs cmd on a new bg thread, onLine gets each output line live, onDone runs at the end. calls: nativeStream.
    fun stream(cmd: String, onLine: (String) -> Unit, onDone: () -> Unit) {
        Thread {
            nativeStream(cmd, onLine)
            onDone()
        }.start()
    }

    // class:Command — holds the joined command string, exec()/submit() to run it.
    class Command(private val joined: String) {

        // function:exec — send joined cmd to almighty, split stdout lines. calls: nativeSendCmd.
        fun exec(): Result {
            val out = nativeSendCmd(joined)
            val lines = if (out.isEmpty()) emptyList() else out.trimEnd('\n').split('\n')
            return Result(lines, emptyList(), 0)
        }

        // function:submit — run exec() on a bg thread, call back on main. calls: exec.
        fun submit(cb: (Result) -> Unit) {
            Thread {
                val r = exec()
                android.os.Handler(android.os.Looper.getMainLooper()).post { cb(r) }
            }.start()
        }
    }

    // class:RawCommand — holds one raw line, exec()/submit() send via nativeSendCmdRaw.
    class RawCommand(private val line: String) {

        // function:exec — send raw line to almighty, split reply lines. calls: nativeSendCmdRaw.
        fun exec(): Result {
            val out = nativeSendCmdRaw(line)
            val lines = if (out.isEmpty()) emptyList() else out.trimEnd('\n').split('\n')
            return Result(lines, emptyList(), 0)
        }

        // function:submit — run exec() on a bg thread, call back on main. calls: exec.
        fun submit(cb: (Result) -> Unit) {
            Thread {
                val r = exec()
                android.os.Handler(android.os.Looper.getMainLooper()).post { cb(r) }
            }.start()
        }
    }

    // class:Result — libsu shape: out/err lists, code int, isSuccess bool.
    class Result(
        val out: List<String>,
        val err: List<String>,
        val code: Int
    ) {
        val isSuccess: Boolean get() = code == 0
    }
}