// Manages the admin app's master password using plain SHA-512 hashing.
// Stores and verifies the password hash in /data/admin/password.sha via root shell.
// No salt, no PBKDF2 — matches PC-side SHA-512 model exactly.
package device.admin

import android.content.Context

// object:PasswordManager — singleton holding all password storage, verification, and hashing logic using /data/admin/password.sha and SHA-512.
object PasswordManager {

    private const val HASH_FILE = "/data/admin/password.sha"

    // function:isSet — checks whether /data/admin/password.sha exists. calls: Shell.cmd.
    fun isSet(ctx: Context): Boolean {
        val r = Shell.cmd("test -f $HASH_FILE && echo yes").exec()
        return r.out.any { it.trim() == "yes" }
    }

    // function:getStoredHash — reads /data/admin/password.sha content, or null if missing. calls: Shell.cmd.
    fun getStoredHash(ctx: Context): String? {
        val r = Shell.cmd("cat $HASH_FILE 2>/dev/null").exec()
        return r.out.firstOrNull()?.takeIf { it.isNotEmpty() }
    }

    // function:set — hashes password with SHA-512 and writes it to /data/admin/password.sha. calls: sha512, Shell.cmd.
    fun set(ctx: Context, password: String) {
        val h = sha512(password)
        Shell.cmd(
            "mkdir -p /data/admin",
            "printf '%s' '$h' > $HASH_FILE"
        ).exec()
    }

    // function:verify — re-hashes the given password and compares against /data/admin/password.sha. calls: sha512, getStoredHash.
    fun verify(ctx: Context, password: String): Boolean {
        val stored = getStoredHash(ctx) ?: return false
        return sha512(password) == stored
    }

    // function:sha512 — computes SHA-512 hex digest of the given string. calls: MessageDigest.getInstance.
    fun sha512(password: String): String {
        val md = java.security.MessageDigest.getInstance("SHA-512")
        return md.digest(password.toByteArray(Charsets.UTF_8))
            .joinToString("") { "%02x".format(it) }
    }
}