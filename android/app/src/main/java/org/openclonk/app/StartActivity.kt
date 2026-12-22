package org.openclonk.app

import android.app.Activity
import android.app.ActivityOptions
import android.content.Intent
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

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.requestFeature(Window.FEATURE_CONTENT_TRANSITIONS)
        window.enterTransition = Fade().setDuration(TouchTheme.motionDuration(this, 250))
        window.exitTransition = Fade().setDuration(TouchTheme.motionDuration(this, 200))
        window.navigationBarColor = TouchTheme.BackgroundBottom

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
        val card = TouchTheme.panel(this)
        val cardWidth = min(
            resources.displayMetrics.widthPixels - TouchTheme.dp(this, 24f),
            TouchTheme.dp(this, 840f)
        )
        card.layoutParams = LinearLayout.LayoutParams(
            cardWidth,
            LinearLayout.LayoutParams.WRAP_CONTENT
        )

        val logo = ImageView(this).apply {
            setImageBitmap(GameGraphics.load(this@StartActivity, "start-logo.png"))
            adjustViewBounds = true
            scaleType = ImageView.ScaleType.FIT_CENTER
            contentDescription = getString(R.string.start_title)
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                TouchTheme.dp(this@StartActivity, 64f)
            ).apply {
                bottomMargin = TouchTheme.dp(this@StartActivity, 2f)
            }
        }
        card.addView(logo)
        addText(card, R.string.start_subtitle, 16f, TouchTheme.Accent, false, 8f)

        val buttonGrid = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER
        }
        val firstColumn = buttonColumn()
        val secondColumn = buttonColumn()
        val thirdColumn = buttonColumn()
        buttonGrid.addView(firstColumn)
        buttonGrid.addView(secondColumn)
        buttonGrid.addView(thirdColumn)
        card.addView(buttonGrid)

        addButton(firstColumn, R.string.start_play) { launchEngine("scen") }
        addButton(firstColumn, R.string.start_network) { launchEngine("net") }
        addButton(firstColumn, R.string.start_tutorial) { launchTutorial() }
        addButton(secondColumn, R.string.start_options) { launchEngine("options") }
        addButton(secondColumn, R.string.start_players, true) { launchEngine("plrsel") }
        addButton(secondColumn, R.string.start_mods, true) { launchEngine("mods") }
        addButton(thirdColumn, R.string.start_about, true) { launchEngine("about") }
        addButton(thirdColumn, R.string.start_exit, true) { finishAffinity() }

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

    private fun buttonColumn(): LinearLayout =
        LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            layoutParams = LinearLayout.LayoutParams(
                0,
                LinearLayout.LayoutParams.WRAP_CONTENT,
                1f
            ).apply {
                leftMargin = TouchTheme.dp(this@StartActivity, 4f)
                rightMargin = TouchTheme.dp(this@StartActivity, 4f)
            }
        }

    private fun addButton(parent: LinearLayout, label: Int, secondary: Boolean = false, action: () -> Unit) {
        parent.addView(TouchTheme.button(this, getString(label), secondary, action))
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
