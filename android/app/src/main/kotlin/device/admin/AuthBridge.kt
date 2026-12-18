// AuthBridge.kt — SecureBox kernel auth bridge. Loads Authenticator native lib,
// exposes verify(password) which runs the full AES challenge → /proc/sb → decrypt
// → verify flow in C++. Returns status int: 1=ok, 0=wrong, -1=no /proc/sb,
// -2=crypto selfcheck fail, -3=write fail, -4=random fail.
// Called from MainActivity's device.admin/auth MethodChannel during unlock.
package device.admin

// object:AuthBridge — JNI bridge to Authenticator.cc.
object AuthBridge {

    init {
        System.load("/data/admin/lib64/libauthenticator.so")
    }

    // native:nativeVerify — runs full SecureBox auth challenge. returns status int.
    private external fun nativeVerify(password: String): Int

    // function:verify — public door. forwards typed password to native, returns status. calls: nativeVerify.
    fun verify(password: String): Int = nativeVerify(password)
}