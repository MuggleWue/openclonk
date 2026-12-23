package org.openclonk.app

import android.app.Activity
import android.content.Intent
import android.graphics.BitmapFactory
import android.graphics.Color
import android.os.Bundle
import android.util.Log
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ProgressBar
import android.widget.TextView
import kotlin.concurrent.thread

/**
 * Loading screen: unpacks the game data after an installation or update and
 * then starts the engine. All menus are part of the engine.
 */
class StartActivity : Activity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        CrashLog.install(this)
        if (GameData.isCurrent(this)) {
            startEngine()
            return
        }
        val message = showLoadingScreen()
        thread(name = "game-data") {
            val error = try {
                GameData.extract(applicationContext)
                null
            } catch (e: Exception) {
                Log.e("OpenClonk", "Could not extract the game data", e)
                e
            }
            runOnUiThread {
                if (isDestroyed) return@runOnUiThread
                if (error == null) {
                    startEngine()
                } else {
                    message.text = getString(R.string.start_error, error.message ?: error.javaClass.simpleName)
                }
            }
        }
    }

    private fun startEngine() {
        startActivity(Intent(this, MainActivity::class.java))
        finish()
        @Suppress("DEPRECATION")
        overridePendingTransition(android.R.anim.fade_in, android.R.anim.fade_out)
    }

    private fun showLoadingScreen(): TextView {
        val background = ImageView(this).apply {
            scaleType = ImageView.ScaleType.CENTER_CROP
            setImageBitmap(loadImage("start-background.jpg"))
            importantForAccessibility = View.IMPORTANT_FOR_ACCESSIBILITY_NO
        }
        val logo = ImageView(this).apply {
            adjustViewBounds = true
            scaleType = ImageView.ScaleType.FIT_CENTER
            setImageBitmap(loadImage("start-logo.png"))
            contentDescription = getString(R.string.start_title)
        }
        val message = TextView(this).apply {
            setText(R.string.start_loading)
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 16f)
            setShadowLayer(6f, 0f, 1f, Color.BLACK)
            gravity = Gravity.CENTER
        }
        val column = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            addView(logo, LinearLayout.LayoutParams(dp(420), dp(96)))
            addView(ProgressBar(this@StartActivity), LinearLayout.LayoutParams(dp(40), dp(40)).apply { topMargin = dp(20) })
            addView(message, LinearLayout.LayoutParams(dp(480), LinearLayout.LayoutParams.WRAP_CONTENT).apply { topMargin = dp(12) })
        }
        setContentView(FrameLayout(this).apply {
            setBackgroundColor(Color.rgb(18, 25, 36))
            addView(background, FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT))
            addView(column, FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT))
        })
        return message
    }

    private fun loadImage(name: String) = try {
        assets.open("menu/$name").use { BitmapFactory.decodeStream(it) }
    } catch (e: Exception) {
        null
    }

    private fun dp(value: Int) = (value * resources.displayMetrics.density).toInt()
}
