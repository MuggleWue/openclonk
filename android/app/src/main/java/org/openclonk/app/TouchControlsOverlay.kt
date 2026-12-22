package org.openclonk.app

import android.content.Context
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.ViewGroup
import android.widget.LinearLayout
import android.widget.RelativeLayout
import android.widget.TextView
import org.libsdl.app.SDLActivity
import org.openclonk.app.ui.TouchTheme

class TouchControlsOverlay(
    context: Context,
    private val onMainMenu: () -> Unit
) : RelativeLayout(context) {
    private val pressedKeys = mutableSetOf<Int>()
    private val buttonResets = mutableListOf<() -> Unit>()

    init {
        isClickable = false
        isFocusable = false
        addView(createMenuButton())
        addView(createMovementButtons())
        addView(createActionButtons())
    }

    fun releaseAll() {
        val keys = pressedKeys.toList()
        pressedKeys.clear()
        for (keyCode in keys) SDLActivity.onNativeKeyUp(keyCode)
        for (reset in buttonResets) reset()
    }

    override fun onDetachedFromWindow() {
        releaseAll()
        super.onDetachedFromWindow()
    }

    private fun createMenuButton(): TextView =
        TouchTheme.button(context, context.getString(R.string.tutorial_main_menu), true) {
            releaseAll()
            onMainMenu()
        }.apply {
            layoutParams = RelativeLayout.LayoutParams(dp(144f), dp(52f)).apply {
                addRule(ALIGN_PARENT_RIGHT)
                addRule(ALIGN_PARENT_TOP)
                rightMargin = dp(12f)
                topMargin = dp(12f)
            }
        }

    private fun createMovementButtons(): LinearLayout {
        val row = LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL
            layoutParams = RelativeLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ).apply {
                addRule(ALIGN_PARENT_LEFT)
                addRule(ALIGN_PARENT_BOTTOM)
                leftMargin = dp(16f)
                bottomMargin = dp(16f)
            }
        }
        row.addView(createHoldButton(R.string.touch_control_left, KeyEvent.KEYCODE_A))
        row.addView(createHoldButton(R.string.touch_control_right, KeyEvent.KEYCODE_D))
        return row
    }

    private fun createActionButtons(): LinearLayout {
        val row = LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL
            layoutParams = RelativeLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ).apply {
                addRule(ALIGN_PARENT_RIGHT)
                addRule(ALIGN_PARENT_BOTTOM)
                rightMargin = dp(16f)
                bottomMargin = dp(16f)
            }
        }
        row.addView(createHoldButton(R.string.touch_control_jump, KeyEvent.KEYCODE_W))
        row.addView(createHoldButton(R.string.touch_control_dig, KeyEvent.KEYCODE_H))
        row.addView(createHoldButton(R.string.touch_control_next, KeyEvent.KEYCODE_N))
        return row
    }

    private fun createHoldButton(label: Int, keyCode: Int): TextView {
        val button = TouchTheme.button(context, context.getString(label), true) {}
        button.setOnClickListener(null)
        button.setPadding(dp(6f), dp(4f), dp(6f), dp(4f))
        button.maxLines = 1
        button.isClickable = true
        button.layoutParams = LinearLayout.LayoutParams(dp(88f), dp(68f)).apply {
            leftMargin = dp(4f)
            rightMargin = dp(4f)
        }
        var pointerId = MotionEvent.INVALID_POINTER_ID
        fun reset() {
            pointerId = MotionEvent.INVALID_POINTER_ID
            button.isPressed = false
            button.animate().scaleX(1f).scaleY(1f).setDuration(TouchTheme.motionDuration(context, 80)).start()
        }
        buttonResets += ::reset
        button.setOnTouchListener { view, event ->
            when (event.actionMasked) {
                MotionEvent.ACTION_DOWN -> {
                    if (pointerId == MotionEvent.INVALID_POINTER_ID) {
                        pointerId = event.getPointerId(0)
                        setKeyPressed(keyCode, true)
                        view.isPressed = true
                        view.animate().scaleX(0.96f).scaleY(0.96f).setDuration(TouchTheme.motionDuration(context, 80)).start()
                    }
                    true
                }
                MotionEvent.ACTION_POINTER_UP -> {
                    if (event.getPointerId(event.actionIndex) == pointerId) {
                        setKeyPressed(keyCode, false)
                        reset()
                        view.performClick()
                    }
                    true
                }
                MotionEvent.ACTION_UP -> {
                    if (event.getPointerId(0) == pointerId) {
                        setKeyPressed(keyCode, false)
                        reset()
                        view.performClick()
                    }
                    true
                }
                MotionEvent.ACTION_CANCEL -> {
                    if (pointerId != MotionEvent.INVALID_POINTER_ID) {
                        setKeyPressed(keyCode, false)
                        reset()
                    }
                    true
                }
                else -> true
            }
        }
        return button
    }

    private fun setKeyPressed(keyCode: Int, pressed: Boolean) {
        if (pressed) {
            if (pressedKeys.add(keyCode)) SDLActivity.onNativeKeyDown(keyCode)
        } else if (pressedKeys.remove(keyCode)) {
            SDLActivity.onNativeKeyUp(keyCode)
        }
    }

    private fun dp(value: Float): Int = TouchTheme.dp(context, value)
}
