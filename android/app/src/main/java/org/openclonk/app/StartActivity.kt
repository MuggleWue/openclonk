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
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.requestFeature(Window.FEATURE_CONTENT_TRANSITIONS)
        window.enterTransition = Fade().setDuration(250)
        window.exitTransition = Fade().setDuration(200)
        window.navigationBarColor = TouchTheme.BackgroundBottom

        val scroll = ScrollView(this).apply {
            isFillViewport = true
            overScrollMode = View.OVER_SCROLL_NEVER
        }
        val outer = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setPadding(
                TouchTheme.dp(this@StartActivity, 16f),
                TouchTheme.dp(this@StartActivity, 24f),
                TouchTheme.dp(this@StartActivity, 16f),
                TouchTheme.dp(this@StartActivity, 24f)
            )
        }
        val card = TouchTheme.panel(this)
        val cardWidth = min(
            resources.displayMetrics.widthPixels - TouchTheme.dp(this, 32f),
            TouchTheme.dp(this, 420f)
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
                TouchTheme.dp(this@StartActivity, 110f)
            ).apply {
                bottomMargin = TouchTheme.dp(this@StartActivity, 2f)
            }
        }
        card.addView(logo)
        addText(card, R.string.start_subtitle, 16f, TouchTheme.Accent, false, 24f)

        addButton(card, R.string.start_play) { launchEngine("scen") }
        addButton(card, R.string.start_network) { launchEngine("net") }
        addButton(card, R.string.start_tutorial) { launchTutorial() }
        addButton(card, R.string.start_options) { launchEngine("options") }
        addButton(card, R.string.start_players, true) { launchEngine("plrsel") }
        addButton(card, R.string.start_mods, true) { launchEngine("mods") }
        addButton(card, R.string.start_about, true) { launchEngine("about") }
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
        card.animate().alpha(1f).translationY(0f).setDuration(350).start()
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

    private fun addButton(card: LinearLayout, label: Int, secondary: Boolean = false, action: () -> Unit) {
        card.addView(TouchTheme.button(this, getString(label), secondary, action))
    }

    private fun launchEngine(screen: String) {
        val intent = Intent(this, MainActivity::class.java)
            .putExtra(MainActivity.EXTRA_START_SCREEN, screen)
            .putExtra(MainActivity.EXTRA_NATIVE_MENU, true)
        startActivity(intent, ActivityOptions.makeSceneTransitionAnimation(this).toBundle())
    }

    private fun launchTutorial() {
        val intent = Intent(this, TutorialActivity::class.java)
        startActivity(intent, ActivityOptions.makeSceneTransitionAnimation(this).toBundle())
    }
}
