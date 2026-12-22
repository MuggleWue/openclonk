package org.openclonk.app

import android.app.Activity
import android.os.Bundle
import android.transition.Fade
import android.view.Gravity
import android.view.Window
import android.widget.LinearLayout
import android.widget.TextView
import org.openclonk.app.ui.GameGraphics
import org.openclonk.app.ui.TouchTheme

class PracticeActivity : Activity() {
    private lateinit var practiceView: GesturePracticeView
    private lateinit var progressView: TextView
    private lateinit var skipButton: TextView

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.requestFeature(Window.FEATURE_CONTENT_TRANSITIONS)
        window.enterTransition = Fade().setDuration(250)
        window.exitTransition = Fade().setDuration(200)
        window.navigationBarColor = TouchTheme.BackgroundBottom

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER_HORIZONTAL
            setPadding(
                TouchTheme.dp(this@PracticeActivity, 12f),
                TouchTheme.dp(this@PracticeActivity, 12f),
                TouchTheme.dp(this@PracticeActivity, 12f),
                TouchTheme.dp(this@PracticeActivity, 12f)
            )
        }
        val title = TouchTheme.text(this, getString(R.string.practice_title), 24f, bold = true)
        title.gravity = Gravity.CENTER
        root.addView(title)

        progressView = TouchTheme.text(this, "", 14f, TouchTheme.TextSecondary)
        progressView.gravity = Gravity.CENTER
        progressView.layoutParams = LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT,
            LinearLayout.LayoutParams.WRAP_CONTENT
        ).apply {
            topMargin = TouchTheme.dp(this@PracticeActivity, 4f)
            bottomMargin = TouchTheme.dp(this@PracticeActivity, 8f)
        }
        root.addView(progressView)

        practiceView = GesturePracticeView(this)
        root.addView(
            practiceView,
            LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                0,
                1f
            ).apply {
                bottomMargin = TouchTheme.dp(this@PracticeActivity, 8f)
            }
        )

        val navigation = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER
        }
        val mainMenuButton = TouchTheme.button(this, getString(R.string.tutorial_main_menu), true) {
            AppNavigation.returnToStart(this@PracticeActivity)
        }
        mainMenuButton.layoutParams = LinearLayout.LayoutParams(
            0,
            LinearLayout.LayoutParams.WRAP_CONTENT,
            1f
        ).apply {
            rightMargin = TouchTheme.dp(this@PracticeActivity, 4f)
        }
        skipButton = TouchTheme.button(this, getString(R.string.practice_skip)) {
            practiceView.skip()
        }
        skipButton.layoutParams = LinearLayout.LayoutParams(
            0,
            LinearLayout.LayoutParams.WRAP_CONTENT,
            1f
        ).apply {
            leftMargin = TouchTheme.dp(this@PracticeActivity, 4f)
            rightMargin = TouchTheme.dp(this@PracticeActivity, 4f)
        }
        val cardsButton = TouchTheme.button(this, getString(R.string.practice_cards), true) {
            finish()
        }
        cardsButton.layoutParams = LinearLayout.LayoutParams(
            0,
            LinearLayout.LayoutParams.WRAP_CONTENT,
            1f
        ).apply {
            leftMargin = TouchTheme.dp(this@PracticeActivity, 4f)
        }
        navigation.addView(mainMenuButton)
        navigation.addView(skipButton)
        navigation.addView(cardsButton)
        root.addView(navigation)
        setContentView(GameGraphics.withBackground(this, root))

        practiceView.onStepChanged = { step, total, finished ->
            progressView.text = if (finished) {
                getString(R.string.practice_done)
            } else {
                getString(R.string.practice_step_counter, step + 1, total)
            }
            skipButton.text = getString(if (finished) R.string.practice_restart else R.string.practice_skip)
        }
        practiceView.dispatchStepChange()
    }
}
