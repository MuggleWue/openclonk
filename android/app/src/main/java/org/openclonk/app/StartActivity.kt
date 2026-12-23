package org.openclonk.app

import android.app.Activity
import android.content.Intent
import android.content.res.Configuration
import android.graphics.BitmapFactory
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.LayerDrawable
import android.graphics.drawable.ScaleDrawable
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
    private lateinit var message: TextView
    private lateinit var percent: TextView
    private lateinit var bar: ProgressBar
    private var surface: View? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        CrashLog.install(this)
        if (GameData.isCurrent(this)) {
            startEngine()
            return
        }
        showLoadingScreen()
        thread(name = "game-data") {
            val error = try {
                GameData.extract(applicationContext) { runOnUiThread { showProgress(it) } }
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
                    percent.visibility = View.GONE
                    bar.visibility = View.GONE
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

    private fun showProgress(value: Int) {
        bar.progress = value
        percent.text = getString(R.string.start_percent, value)
    }

    // Looks like the loading screen of the engine (C4LoaderScreen), see docs/menu-design.md
    private fun showLoadingScreen() {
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
        message = TextView(this).apply {
            setText(R.string.start_loading)
            setTextColor(TEXT_PRIMARY)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 16f)
        }
        percent = TextView(this).apply {
            setTextColor(TEXT_PRIMARY)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 16f)
            typeface = Typeface.DEFAULT_BOLD
        }
        bar = ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal).apply {
            max = 100
            progressDrawable = LayerDrawable(arrayOf(
                capsule(BUTTON),
                ScaleDrawable(capsule(ACCENT), Gravity.START, 1f, -1f),
            )).apply {
                setId(0, android.R.id.background)
                setId(1, android.R.id.progress)
            }
        }
        val texts = LinearLayout(this).apply {
            addView(message, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
            addView(percent)
        }
        val surface = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(20), dp(18), dp(20), dp(18))
            setBackground(GradientDrawable().apply {
                setColor(SURFACE)
                setStroke(dp(1), STROKE)
                cornerRadius = dp(24).toFloat()
            })
            addView(texts)
            addView(bar, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(10)).apply { topMargin = dp(12) })
        }
        showProgress(0)
        val content = FrameLayout(this).apply {
            setBackgroundColor(Color.rgb(18, 25, 36))
            addView(background, FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT))
            addView(logo, FrameLayout.LayoutParams(dp(420), dp(96), Gravity.CENTER))
            addView(surface, FrameLayout.LayoutParams(FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.BOTTOM or Gravity.CENTER_HORIZONTAL).apply {
                setMargins(dp(20), dp(20), dp(20), dp(20))
            })
        }
        this.surface = surface
        fitLoadingScreen()
        setContentView(content)
    }

    // The width of the screen changes when a foldable device is folded or unfolded.
    private fun fitLoadingScreen() {
        val surface = surface ?: return
        surface.layoutParams = surface.layoutParams.apply {
            width = minOf(dp(560), dp(resources.configuration.screenWidthDp) - 2 * dp(20))
        }
    }

    override fun onConfigurationChanged(newConfig: Configuration) {
        super.onConfigurationChanged(newConfig)
        fitLoadingScreen()
    }

    private fun capsule(color: Int) = GradientDrawable().apply {
        setColor(color)
        cornerRadius = dp(5).toFloat()
    }

    private fun loadImage(name: String) = try {
        assets.open("menu/$name").use { BitmapFactory.decodeStream(it) }
    } catch (e: Exception) {
        null
    }

    private fun dp(value: Int) = (value * resources.displayMetrics.density).toInt()

    private companion object {
        // Color tokens of docs/menu-design.md; the surface is stronger, as there is no blur here
        const val SURFACE = 0xDB121924.toInt()
        const val STROKE = 0x99FFFFFF.toInt()
        const val BUTTON = 0x2EFFFFFF
        const val ACCENT = 0xFF8AB4FF.toInt()
        const val TEXT_PRIMARY = 0xFFF4F7FB.toInt()
    }
}
