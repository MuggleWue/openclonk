package org.openclonk.app

import android.app.Activity
import android.app.ActivityOptions
import android.content.Intent
import android.os.Bundle
import android.transition.Fade
import android.view.GestureDetector
import android.view.Gravity
import android.view.MotionEvent
import android.view.Window
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.TextView
import org.openclonk.app.ui.GameGraphics
import org.openclonk.app.ui.TouchTheme
import kotlin.math.abs

class TutorialActivity : Activity() {
    private data class Icon(val asset: String, val width: Int, val height: Int, val index: Int)
    private data class Card(val title: Int, val text: Int, val icon: Icon)

    private val cards = listOf(
        Card(R.string.card_tap_title, R.string.card_tap_text, Icon("tutorial-hands.png", 64, 64, 3)),
        Card(R.string.card_long_press_title, R.string.card_long_press_text, Icon("tutorial-hands.png", 64, 64, 1)),
        Card(R.string.card_drag_title, R.string.card_drag_text, Icon("tutorial-hands.png", 64, 64, 4)),
        Card(R.string.card_pan_title, R.string.card_pan_text, Icon("tutorial-cursor.png", 50, 50, 1)),
        Card(R.string.card_pinch_title, R.string.card_pinch_text, Icon("tutorial-hands.png", 64, 64, 5)),
        Card(R.string.card_menu_title, R.string.card_menu_text, Icon("tutorial-menu.png", 70, 105, 2))
    )

    private var cardIndex = 0
    private var animating = false
    private lateinit var cardContainer: FrameLayout
    private lateinit var backButton: TextView
    private lateinit var nextButton: TextView
    private lateinit var gestureDetector: GestureDetector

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
                TouchTheme.dp(this@TutorialActivity, 12f),
                TouchTheme.dp(this@TutorialActivity, 12f),
                TouchTheme.dp(this@TutorialActivity, 12f),
                TouchTheme.dp(this@TutorialActivity, 12f)
            )
        }
        val title = TouchTheme.text(this, getString(R.string.tutorial_title), 24f, bold = true)
        title.gravity = Gravity.CENTER
        title.layoutParams = LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT,
            LinearLayout.LayoutParams.WRAP_CONTENT
        ).apply {
            bottomMargin = TouchTheme.dp(this@TutorialActivity, 8f)
        }
        root.addView(title)

        cardContainer = FrameLayout(this)
        root.addView(
            cardContainer,
            LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                0,
                1f
            )
        )

        val navigation = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER
            setPadding(0, TouchTheme.dp(this@TutorialActivity, 8f), 0, 0)
        }
        val mainMenuButton = TouchTheme.button(this, getString(R.string.tutorial_main_menu), true) {
            AppNavigation.returnToStart(this@TutorialActivity)
        }
        mainMenuButton.layoutParams = LinearLayout.LayoutParams(
            0,
            LinearLayout.LayoutParams.WRAP_CONTENT,
            1f
        ).apply {
            rightMargin = TouchTheme.dp(this@TutorialActivity, 4f)
        }
        backButton = TouchTheme.button(this, getString(R.string.tutorial_back), true) {
            showCard(cardIndex - 1, -1)
        }
        backButton.layoutParams = LinearLayout.LayoutParams(
            0,
            LinearLayout.LayoutParams.WRAP_CONTENT,
            1f
        ).apply {
            leftMargin = TouchTheme.dp(this@TutorialActivity, 4f)
            rightMargin = TouchTheme.dp(this@TutorialActivity, 4f)
        }
        nextButton = TouchTheme.button(this, getString(R.string.tutorial_next)) {
            if (cardIndex == cards.lastIndex) startPractice() else showCard(cardIndex + 1, 1)
        }
        nextButton.layoutParams = LinearLayout.LayoutParams(
            0,
            LinearLayout.LayoutParams.WRAP_CONTENT,
            1f
        ).apply {
            leftMargin = TouchTheme.dp(this@TutorialActivity, 4f)
        }
        navigation.addView(mainMenuButton)
        navigation.addView(backButton)
        navigation.addView(nextButton)
        root.addView(navigation)
        setContentView(GameGraphics.withBackground(this, root))

        gestureDetector = GestureDetector(this, object : GestureDetector.SimpleOnGestureListener() {
            override fun onDown(event: MotionEvent): Boolean = true

            override fun onFling(
                start: MotionEvent?,
                end: MotionEvent,
                velocityX: Float,
                velocityY: Float
            ): Boolean {
                if (start == null) return false
                val dx = end.x - start.x
                val dy = end.y - start.y
                if (abs(dx) > abs(dy) && abs(dx) > TouchTheme.dp(this@TutorialActivity, 60f) && abs(velocityX) > 500f) {
                    val direction = if (dx < 0f) 1 else -1
                    showCard(cardIndex + direction, direction)
                    return true
                }
                return false
            }
        })
        cardContainer.setOnTouchListener { _, event ->
            gestureDetector.onTouchEvent(event)
        }
        showCard(0, 0)
    }

    private fun showCard(newIndex: Int, direction: Int) {
        if (animating || newIndex !in cards.indices) return
        val oldCard = cardContainer.getChildAt(0)
        if (oldCard == null) {
            cardIndex = newIndex
            renderCard(direction)
            updateNavigation()
            return
        }

        animating = true
        oldCard.animate()
            .alpha(0f)
            .translationX((-direction * TouchTheme.dp(this, 40f)).toFloat())
            .setDuration(140)
            .withEndAction {
                cardContainer.removeView(oldCard)
                cardIndex = newIndex
                renderCard(direction)
                updateNavigation()
                val newCard = cardContainer.getChildAt(0)
                newCard.animate()
                    .alpha(1f)
                    .translationX(0f)
                    .setDuration(200)
                    .withEndAction { animating = false }
                    .start()
            }
            .start()
    }

    private fun renderCard(direction: Int) {
        val card = TouchTheme.panel(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER
            setPadding(
                TouchTheme.dp(this@TutorialActivity, 16f),
                TouchTheme.dp(this@TutorialActivity, 12f),
                TouchTheme.dp(this@TutorialActivity, 16f),
                TouchTheme.dp(this@TutorialActivity, 12f)
            )
        }
        card.layoutParams = FrameLayout.LayoutParams(
            FrameLayout.LayoutParams.MATCH_PARENT,
            FrameLayout.LayoutParams.MATCH_PARENT
        ).apply {
            setMargins(
                TouchTheme.dp(this@TutorialActivity, 4f),
                TouchTheme.dp(this@TutorialActivity, 4f),
                TouchTheme.dp(this@TutorialActivity, 4f),
                TouchTheme.dp(this@TutorialActivity, 4f)
            )
        }

        val icon = ImageView(this).apply {
            val graphic = cards[cardIndex].icon
            setImageBitmap(GameGraphics.frame(this@TutorialActivity, graphic.asset, graphic.width, graphic.height, graphic.index))
            scaleType = ImageView.ScaleType.FIT_CENTER
            adjustViewBounds = true
            contentDescription = getString(cards[cardIndex].title)
            layoutParams = LinearLayout.LayoutParams(
                TouchTheme.dp(this@TutorialActivity, 96f),
                TouchTheme.dp(this@TutorialActivity, 96f)
            ).apply {
                rightMargin = TouchTheme.dp(this@TutorialActivity, 20f)
            }
        }
        card.addView(icon)

        val textColumn = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER_VERTICAL
            layoutParams = LinearLayout.LayoutParams(
                0,
                LinearLayout.LayoutParams.WRAP_CONTENT,
                1f
            )
        }
        card.addView(textColumn)

        val counter = TouchTheme.text(
            this,
            getString(R.string.tutorial_card_counter, cardIndex + 1, cards.size),
            14f,
            TouchTheme.TextSecondary
        )
        counter.gravity = Gravity.CENTER
        textColumn.addView(counter)
        textColumn.addView(TouchTheme.space(this, 8f))

        val title = TouchTheme.text(this, getString(cards[cardIndex].title), 24f, bold = true)
        title.gravity = Gravity.CENTER
        textColumn.addView(title)
        textColumn.addView(TouchTheme.space(this, 8f))

        val text = TouchTheme.text(this, getString(cards[cardIndex].text), 18f, TouchTheme.TextSecondary)
        text.gravity = Gravity.CENTER
        textColumn.addView(text)

        card.alpha = 0f
        card.translationX = (direction * TouchTheme.dp(this, 40f)).toFloat()
        cardContainer.addView(card)
        card.animate().alpha(1f).translationX(0f).setDuration(220).start()
    }

    private fun updateNavigation() {
        backButton.isEnabled = cardIndex > 0
        backButton.alpha = if (cardIndex > 0) 1f else 0.4f
        nextButton.text = getString(
            if (cardIndex == cards.lastIndex) R.string.tutorial_start_practice else R.string.tutorial_next
        )
    }

    private fun startPractice() {
        val intent = Intent(this, MainActivity::class.java)
            .putExtra(MainActivity.EXTRA_TOUCH_PRACTICE, true)
            .putExtra(MainActivity.EXTRA_NATIVE_MENU, true)
        startActivity(intent, ActivityOptions.makeSceneTransitionAnimation(this).toBundle())
    }

    @Suppress("DEPRECATION")
    override fun onBackPressed() {
        if (cardIndex > 0) showCard(cardIndex - 1, -1) else super.onBackPressed()
    }
}
