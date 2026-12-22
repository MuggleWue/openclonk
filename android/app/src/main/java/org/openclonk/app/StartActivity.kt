package org.openclonk.app

import android.app.Activity
import android.app.ActivityOptions
import android.content.Intent
import android.content.res.Configuration
import android.os.Bundle
import android.transition.Fade
import android.view.Gravity
import android.view.View
import android.view.Window
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import org.openclonk.app.ui.GameGraphics
import org.openclonk.app.ui.TouchTheme
import kotlin.math.min

class StartActivity : Activity() {
    companion object {
        private const val RELEASE_NOTES_PREFS = "release-notes"
        private const val RELEASE_NOTES_VERSION = "seen-version-code"
    }

    @Suppress("DEPRECATION")
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        CrashLog.install(this)
        window.requestFeature(Window.FEATURE_CONTENT_TRANSITIONS)
        window.enterTransition = Fade().setDuration(TouchTheme.motionDuration(this, 250))
        window.exitTransition = Fade().setDuration(TouchTheme.motionDuration(this, 200))
        window.navigationBarColor = TouchTheme.BackgroundBottom

        val isLandscape = resources.configuration.orientation == Configuration.ORIENTATION_LANDSCAPE
        val scroll = ScrollView(this).apply {
            isFillViewport = true
            overScrollMode = View.OVER_SCROLL_NEVER
        }
        val outer = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setPadding(
                TouchTheme.dp(this@StartActivity, 12f),
                TouchTheme.dp(this@StartActivity, 8f),
                TouchTheme.dp(this@StartActivity, 12f),
                TouchTheme.dp(this@StartActivity, 8f)
            )
        }
        val card = TouchTheme.panel(this).apply {
            setPadding(
                TouchTheme.dp(this@StartActivity, 16f),
                TouchTheme.dp(this@StartActivity, 20f),
                TouchTheme.dp(this@StartActivity, 16f),
                TouchTheme.dp(this@StartActivity, 20f)
            )
        }
        val cardWidth = min(
            resources.displayMetrics.widthPixels - TouchTheme.dp(this, 24f),
            TouchTheme.dp(this, if (isLandscape) 840f else 560f)
        )
        card.layoutParams = LinearLayout.LayoutParams(
            cardWidth,
            LinearLayout.LayoutParams.WRAP_CONTENT
        )
        scroll.setOnApplyWindowInsetsListener { _, insets ->
            val horizontalInsets = insets.systemWindowInsetLeft + insets.systemWindowInsetRight
            outer.setPadding(
                TouchTheme.dp(this@StartActivity, 12f) + insets.systemWindowInsetLeft,
                TouchTheme.dp(this@StartActivity, 8f) + insets.systemWindowInsetTop,
                TouchTheme.dp(this@StartActivity, 12f) + insets.systemWindowInsetRight,
                TouchTheme.dp(this@StartActivity, 8f) + insets.systemWindowInsetBottom
            )
            val availableWidth = (resources.displayMetrics.widthPixels - horizontalInsets - TouchTheme.dp(this@StartActivity, 24f)).coerceAtLeast(0)
            val layoutParams = card.layoutParams as LinearLayout.LayoutParams
            layoutParams.width = min(availableWidth, TouchTheme.dp(this@StartActivity, if (isLandscape) 840f else 560f))
            card.layoutParams = layoutParams
            insets
        }

        val logo = ImageView(this).apply {
            setImageBitmap(GameGraphics.load(this@StartActivity, "start-logo.png"))
            adjustViewBounds = true
            scaleType = ImageView.ScaleType.FIT_CENTER
            contentDescription = getString(R.string.start_title)
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                TouchTheme.dp(this@StartActivity, if (isLandscape) 64f else 88f)
            ).apply {
                bottomMargin = TouchTheme.dp(this@StartActivity, 2f)
            }
        }
        card.addView(logo)
        addText(card, R.string.start_subtitle, 16f, TouchTheme.Accent, false, 8f)
        addButton(card, R.string.start_play) { launchEngine("scen") }
        card.addView(TouchTheme.space(this, 4f))

        val primaryRow = buttonRow()
        addGridButton(primaryRow, R.string.start_network) { launchEngine("net") }
        addGridButton(primaryRow, R.string.start_tutorial) { launchTutorial() }
        card.addView(primaryRow)
        card.addView(TouchTheme.space(this, 8f))

        val firstActionRow = buttonRow()
        addGridButton(firstActionRow, R.string.start_options) { launchEngine("options") }
        addGridButton(firstActionRow, R.string.start_players) { launchEngine("plrsel") }
        if (isLandscape) {
            addGridButton(firstActionRow, R.string.start_mods) { launchEngine("mods") }
            addGridButton(firstActionRow, R.string.start_about) { launchEngine("about") }
            card.addView(firstActionRow)
        } else {
            card.addView(firstActionRow)
            val secondActionRow = buttonRow()
            addGridButton(secondActionRow, R.string.start_mods) { launchEngine("mods") }
            addGridButton(secondActionRow, R.string.start_about) { launchEngine("about") }
            card.addView(secondActionRow)
        }
        card.addView(TouchTheme.space(this, 8f))
        addButton(card, R.string.start_exit, true) { finishAffinity() }

        outer.addView(card)
        scroll.addView(
            outer,
            FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT
            )
        )
        setContentView(GameGraphics.withBackground(this, scroll))

        card.alpha = 0f
        card.translationY = TouchTheme.dp(this, 24f).toFloat()
        card.animate().alpha(1f).translationY(0f).setDuration(TouchTheme.motionDuration(this, 350)).start()
        showReleaseNotesIfNeeded()
    }

    @Suppress("DEPRECATION")
    private fun showReleaseNotesIfNeeded() {
        val packageInfo = packageManager.getPackageInfo(packageName, 0)
        val preferences = getSharedPreferences(RELEASE_NOTES_PREFS, MODE_PRIVATE)
        if (preferences.getInt(RELEASE_NOTES_VERSION, 0) == packageInfo.versionCode) return
        preferences.edit().putInt(RELEASE_NOTES_VERSION, packageInfo.versionCode).apply()
        TouchTheme.showMessageDialog(
            this,
            getString(R.string.release_notes_title, packageInfo.versionName),
            getString(R.string.release_notes_text)
        )
    }

    private fun addText(
        card: LinearLayout,
        label: Int,
        sizeSp: Float,
        color: Int,
        bold: Boolean,
        bottomMarginDp: Float
    ): TextView {
        val view = TouchTheme.text(this, getString(label), sizeSp, color, bold)
        view.gravity = Gravity.CENTER
        view.layoutParams = LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT,
            LinearLayout.LayoutParams.WRAP_CONTENT
        ).apply {
            bottomMargin = TouchTheme.dp(this@StartActivity, bottomMarginDp)
        }
        card.addView(view)
        return view
    }

    private fun buttonRow(): LinearLayout =
        LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            isBaselineAligned = false
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            )
        }

    private fun addButton(parent: LinearLayout, label: Int, secondary: Boolean = false, action: () -> Unit) {
        parent.addView(TouchTheme.button(this, getString(label), secondary, action))
    }

    private fun addGridButton(parent: LinearLayout, label: Int, action: () -> Unit) {
        val button = TouchTheme.button(this, getString(label), true, action)
        button.layoutParams = LinearLayout.LayoutParams(
            0,
            LinearLayout.LayoutParams.WRAP_CONTENT,
            1f
        ).apply {
            leftMargin = TouchTheme.dp(this@StartActivity, 4f)
            rightMargin = TouchTheme.dp(this@StartActivity, 4f)
        }
        parent.addView(button)
    }

    private fun launchEngine(screen: String) {
        val intent = Intent(this, MainActivity::class.java)
            .putExtra(MainActivity.EXTRA_START_SCREEN, screen)
            .putExtra(MainActivity.EXTRA_NATIVE_MENU, true)
        startActivity(intent, ActivityOptions.makeSceneTransitionAnimation(this).toBundle())
    }

    private fun launchTutorial() {
        val intent = Intent(this, MainActivity::class.java)
            .putExtra(MainActivity.EXTRA_TOUCH_PRACTICE, true)
            .putExtra(MainActivity.EXTRA_NATIVE_MENU, true)
        startActivity(intent, ActivityOptions.makeSceneTransitionAnimation(this).toBundle())
    }
}
