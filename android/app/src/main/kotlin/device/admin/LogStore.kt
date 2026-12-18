// LogStore.kt — singleton log store. Holds the message list permanently in Kotlin.
// EngineBrain calls push() to add logs. MainActivity calls getMessages() for initial load.
// Dart only receives logs via logUpdate MethodChannel — no logic here, just storage 📦
package device.admin

object LogStore {
    // _messages — permanent log list, max 300 entries 📦
    private val _messages = mutableListOf("Waiting for PC...")

    // _listeners — callbacks fired live on every new push 🔥
    private val _listeners = mutableListOf<(String) -> Unit>()

    // function:addListener — registers a callback that fires on every new log line. calls: nothing.
    fun addListener(cb: (String) -> Unit) {
        synchronized(_listeners) { _listeners.add(cb) }
    }

    // function:removeListener — unregisters a previously added callback. calls: nothing.
    fun removeListener(cb: (String) -> Unit) {
        synchronized(_listeners) { _listeners.remove(cb) }
    }

    // function:push — appends a message under _messages lock, trims to 300
    // max, then fires all listeners OUTSIDE the lock (avoids deadlock if a
    // listener calls back into LogStore). calls: listeners.
    fun push(msg: String) {
        synchronized(_messages) {
            _messages.add(msg)
            if (_messages.size > 300) _messages.removeAt(0)
        }
        synchronized(_listeners) { _listeners.toList() }.forEach { it(msg) }
    }

    // function:getMessages — returns a snapshot of the current message list
    // under _messages lock so it's safe from concurrent pushes. calls: nothing.
    fun getMessages(): List<String> = synchronized(_messages) { _messages.toList() }

    // function:clear — wipes the entire stored message list under _messages lock. calls: nothing.
    fun clear() {
        synchronized(_messages) { _messages.clear() }
    }
}