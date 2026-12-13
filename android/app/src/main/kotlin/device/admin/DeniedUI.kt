// DeniedUI.kt — plain Activity shown when esclator reports HOLD, meaning
// /proc/selset is missing and our SelSet.ko kernel friend never loaded.
// No Flutter, no EngineBrain, no daemons — just a static screen telling
// the user Super User was denied. MainActivity launches this and finishes
// itself so the user can never reach any privileged feature. 🔒
package device.admin

import android.app.Activity
import android.os.Bundle
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import android.util.TypedValue
import android.view.Gravity
import android.widget.LinearLayout
import android.widget.TextView

// class:DeniedUI — static Activity showing the SU-denied message.
class DeniedUI : Activity() {

    // function:onCreate — builds a plain dark screen with "Super User Denied" text, hides system bars. calls: setContentView, WindowCompat.getInsetsController, hide.
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val bars = WindowCompat.getInsetsController(window, window.decorView)
        bars.systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
        bars.hide(WindowInsetsCompat.Type.systemBars())
        val root = LinearLayout(this)
        root.orientation = LinearLayout.VERTICAL
        root.gravity = Gravity.CENTER
        root.setBackgroundColor(0xFF0D0D0D.toInt())

        val title = TextView(this)
        title.text = "Super User Denied"
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 28f)
        title.setTextColor(0xFFFF5252.toInt())

        val sub = TextView(this)
        sub.text = "kernel friend not found"
        sub.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
        sub.setTextColor(0xFF888888.toInt())

        val gap = android.view.View(this)
        gap.layoutParams = LinearLayout.LayoutParams(1, 24)

        root.addView(title)
        root.addView(gap)
        root.addView(sub)
        setContentView(root)
    }
}