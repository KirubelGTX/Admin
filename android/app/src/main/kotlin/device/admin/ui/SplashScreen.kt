// SplashScreen.kt — launcher Activity shown while loader/almighty boot chain runs.
// Polls bootState every 100ms. Routes to DeniedUI on nonroot,
// MainActivity on ready, or shows timeout UI after 20s. No Flutter here.
package device.admin.ui

import android.app.Activity
import device.admin.AdminApplication
import device.admin.DeniedUI
import device.admin.MainActivity
import device.admin.ui.SplashScreen
import android.content.Intent
import android.os.Bundle
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView

// class:SplashScreen — boot gate. polls bootState, routes to DeniedUI/MainActivity/timeout. calls: startActivity.
class SplashScreen : Activity() {

    private val handler = Handler(Looper.getMainLooper())
    private var elapsedMs = 0L
    private var messageText: TextView? = null
    private var retryButton: Button? = null
    private var pollRunnable: Runnable? = null

    // function:onCreate — builds splash UI, starts 100ms poll loop, hides system bars. calls: buildUi, startPolling, WindowCompat.getInsetsController, hide.
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val bars = WindowCompat.getInsetsController(window, window.decorView)
        bars.systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
        bars.hide(WindowInsetsCompat.Type.systemBars())
        buildUi()
        startPolling()
    }

    // function:buildUi — vertical black layout with "Booting…" text + hidden Retry button. calls: LinearLayout.addView.
    private fun buildUi() {
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setBackgroundColor(0xFF000000.toInt())
        }
        val title = TextView(this).apply {
            text = "Booting…"
            setTextColor(0xFFFFFFFF.toInt())
            textSize = 22f
            gravity = Gravity.CENTER
        }
        messageText = title
        root.addView(title)
        val btn = Button(this).apply {
            text = "Retry"
            visibility = View.GONE
            setOnClickListener { recreate() }
        }
        retryButton = btn
        root.addView(btn)
        setContentView(root)
    }

    // function:startPolling — 100ms Handler loop, times out at 20s, otherwise re-checks. calls: checkBoot, handler.postDelayed.
    private fun startPolling() {
        val r = object : Runnable {
            override fun run() {
                if (checkBoot()) return
                elapsedMs += 100
                if (elapsedMs >= 20_000L) {
                    messageText?.text = "Boot timed out"
                    retryButton?.visibility = View.VISIBLE
                    return
                }
                handler.postDelayed(this, 100)
            }
        }
        pollRunnable = r
        handler.post(r)
    }

    // function:checkBoot — true if routed away (nonroot → DeniedUI, root → MainActivity). false means keep waiting. calls: startActivity.
    private fun checkBoot(): Boolean {
        val app = application as AdminApplication
        if (app.bootState == "nonroot") {
            startActivity(Intent(this, DeniedUI::class.java))
            finish()
            return true
        }
        if (app.bootState == "root") {
            startActivity(Intent(this, MainActivity::class.java))
            finish()
            return true
        }
        return false
    }

    // function:onDestroy — cancels pending poll runnable so no leak. calls: handler.removeCallbacks.
    override fun onDestroy() {
        pollRunnable?.let { handler.removeCallbacks(it) }
        pollRunnable = null
        super.onDestroy()
    }
}