// AvalancheEngine.kt — XXH3 64-bit file integrity engine for admin Android side.
// Calls native AvalancheEngine.cc via JNI for real XXH3 64-bit hash.
// Called by FileTransferManager after all chunks are sent. 🧠

package device.admin

// object:AvalancheEngine — singleton that owns XXH3 64-bit hashing for file integrity via JNI.
object AvalancheEngine {

    init {
        System.load("/data/admin/lib64/libavalancheengine.so")
    }

    // function:xxh3Hex — JNI call into AvalancheEngine.cc, returns lowercase 16-char XXH3 hex string.
    external fun xxh3Hex(data: ByteArray): String
}