package org.openclonk.app

import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Typeface
import android.text.Layout
import android.text.StaticLayout
import android.text.TextPaint
import android.util.AttributeSet
import android.util.TypedValue
import android.view.MotionEvent
import android.view.View
import android.view.ViewConfiguration
import org.openclonk.app.ui.TouchTheme
import kotlin.math.sqrt

class GesturePracticeView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null
) : View(context, attrs) {
    enum class Step { TAP, LONG_PRESS, DRAG, PAN, PINCH, DONE }

    var onStepChanged: ((step: Int, total: Int, finished: Boolean) -> Unit)? = null

    private val shapePaint = Paint(Paint.ANTI_ALIAS_FLAG)
    private val textPaint = TextPaint(Paint.ANTI_ALIAS_FLAG)
    private val touchSlop = ViewConfiguration.get(context).scaledTouchSlop
    private var step = Step.TAP
    private var pressed = false
    private var hasTouch = false
    private var hasSecondTouch = false
    private var downTime = 0L
    private var downX = 0f
    private var downY = 0f
    private var lastX = 0f
    private var lastY = 0f
    private var lastX2 = 0f
    private var lastY2 = 0f
    private var startMidX = 0f
    private var startMidY = 0f
    private var startDistance = 0f

    private val longPressRunnable = Runnable {
        if (pressed && step == Step.LONG_PRESS && distance(downX, downY, lastX, lastY) <= touchSlop * 2) {
            completeStep()
        }
    }

    init {
        isClickable = true
        isFocusable = true
        dispatchStepChange()
    }

    fun skip() {
        if (step == Step.DONE) {
            step = Step.TAP
            clearGesture()
            dispatchStepChange()
            invalidate()
        } else {
            completeStep()
        }
    }

    fun dispatchStepChange() {
        contentDescription = context.getString(R.string.practice_area_description) + ". " + instruction()
        onStepChanged?.invoke(step.ordinal, Step.DONE.ordinal, step == Step.DONE)
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                parent?.requestDisallowInterceptTouchEvent(true)
                pressed = true
                hasTouch = true
                hasSecondTouch = false
                downTime = event.eventTime
                downX = event.x
                downY = event.y
                lastX = event.x
                lastY = event.y
                startDistance = 0f
                if (step == Step.LONG_PRESS) postDelayed(longPressRunnable, 500L)
                invalidate()
                return true
            }
            MotionEvent.ACTION_POINTER_DOWN -> {
                if (event.pointerCount >= 2) {
                    hasSecondTouch = true
                    lastX2 = event.getX(1)
                    lastY2 = event.getY(1)
                    startMidX = (event.getX(0) + event.getX(1)) / 2f
                    startMidY = (event.getY(0) + event.getY(1)) / 2f
                    startDistance = fingerDistance(event)
                }
                return true
            }
            MotionEvent.ACTION_MOVE -> {
                if (!pressed) return true
                lastX = event.getX(0)
                lastY = event.getY(0)
                hasTouch = true
                if (event.pointerCount >= 2) {
                    hasSecondTouch = true
                    lastX2 = event.getX(1)
                    lastY2 = event.getY(1)
                }
                when (step) {
                    Step.LONG_PRESS -> {
                        if (distance(downX, downY, lastX, lastY) > touchSlop * 2) {
                            removeCallbacks(longPressRunnable)
                        }
                    }
                    Step.DRAG -> {
                        if (distance(downX, downY, lastX, lastY) > dp(80f)) completeStep()
                    }
                    Step.PAN -> {
                        if (event.pointerCount >= 2 && startDistance > 0f) {
                            val midX = (event.getX(0) + event.getX(1)) / 2f
                            val midY = (event.getY(0) + event.getY(1)) / 2f
                            if (distance(startMidX, startMidY, midX, midY) > dp(60f)) completeStep()
                        }
                    }
                    Step.PINCH -> {
                        if (event.pointerCount >= 2 && startDistance > 0f) {
                            val factor = fingerDistance(event) / startDistance
                            if (factor >= 1.3f || factor <= 0.77f) completeStep()
                        }
                    }
                    else -> Unit
                }
                invalidate()
                return true
            }
            MotionEvent.ACTION_UP -> {
                performClick()
                if (step == Step.TAP && pressed && event.eventTime - downTime <= 300L &&
                    distance(downX, downY, event.x, event.y) <= touchSlop * 2
                ) {
                    completeStep()
                } else {
                    clearGesture()
                }
                invalidate()
                return true
            }
            MotionEvent.ACTION_CANCEL -> {
                clearGesture()
                invalidate()
                return true
            }
        }
        return super.onTouchEvent(event)
    }

    override fun performClick(): Boolean = super.performClick()

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        val w = width.toFloat()
        val h = height.toFloat()
        val compact = h < dp(280f)
        val radius = dp(24f).toFloat()

        shapePaint.style = Paint.Style.FILL
        shapePaint.color = 0xCC101822.toInt()
        canvas.drawRoundRect(0f, 0f, w, h, radius, radius, shapePaint)
        shapePaint.style = Paint.Style.STROKE
        shapePaint.strokeWidth = dp(2f).toFloat()
        shapePaint.color = if (pressed) TouchTheme.Accent else TouchTheme.Stroke
        canvas.drawRoundRect(0f, 0f, w, h, radius, radius, shapePaint)

        drawTextBlock(
            canvas,
            instruction(),
            dp(if (compact) 10f else 20f).toFloat(),
            if (compact) 18f else 20f,
            TouchTheme.TextPrimary,
            true
        )
        val secondary = if (step == Step.DONE) {
            context.getString(R.string.practice_done_text)
        } else {
            context.getString(R.string.practice_hint)
        }
        val secondaryTop = if (compact) h - dp(60f) else h * 0.76f
        drawTextBlock(
            canvas,
            secondary,
            secondaryTop,
            if (compact) 13f else 14f,
            TouchTheme.TextSecondary,
            false
        )

        val centerX = w / 2f
        val centerY = h * (if (compact) 0.43f else 0.52f)
        val gestureRadius = dp(if (compact) 38f else 54f).toFloat()
        shapePaint.style = Paint.Style.FILL
        shapePaint.color = 0x334F46E5.toInt()
        canvas.drawCircle(centerX, centerY, gestureRadius, shapePaint)
        shapePaint.style = Paint.Style.STROKE
        shapePaint.strokeWidth = dp(2f).toFloat()
        shapePaint.color = TouchTheme.Accent
        canvas.drawCircle(centerX, centerY, gestureRadius, shapePaint)

        shapePaint.style = Paint.Style.FILL
        shapePaint.color = 0xAA8AB4FF.toInt()
        if (hasTouch) {
            canvas.drawCircle(lastX, lastY, dp(22f).toFloat(), shapePaint)
            if (hasSecondTouch && (step == Step.PAN || step == Step.PINCH)) {
                canvas.drawCircle(lastX2, lastY2, dp(22f).toFloat(), shapePaint)
            }
        } else {
            canvas.drawCircle(centerX, centerY, dp(22f).toFloat(), shapePaint)
        }

        val dotRadius = dp(5f).toFloat()
        val spacing = dp(22f).toFloat()
        val startX = centerX - spacing * (Step.DONE.ordinal - 1) / 2f
        val dotBottom = dp(if (compact) 14f else 24f).toFloat()
        for (index in 0 until Step.DONE.ordinal) {
            shapePaint.color = when {
                index < step.ordinal -> TouchTheme.Accent
                index == step.ordinal -> TouchTheme.TextPrimary
                else -> 0xFF435166.toInt()
            }
            canvas.drawCircle(startX + index * spacing, h - dotBottom, dotRadius, shapePaint)
        }
    }

    override fun onDetachedFromWindow() {
        removeCallbacks(longPressRunnable)
        super.onDetachedFromWindow()
    }

    private fun completeStep() {
        removeCallbacks(longPressRunnable)
        step = when (step) {
            Step.TAP -> Step.LONG_PRESS
            Step.LONG_PRESS -> Step.DRAG
            Step.DRAG -> Step.PAN
            Step.PAN -> Step.PINCH
            Step.PINCH -> Step.DONE
            Step.DONE -> Step.DONE
        }
        clearGesture()
        dispatchStepChange()
        invalidate()
    }

    private fun clearGesture() {
        pressed = false
        hasTouch = false
        hasSecondTouch = false
        startDistance = 0f
        removeCallbacks(longPressRunnable)
    }

    private fun instruction(): String = when (step) {
        Step.TAP -> context.getString(R.string.practice_tap)
        Step.LONG_PRESS -> context.getString(R.string.practice_long_press)
        Step.DRAG -> context.getString(R.string.practice_drag)
        Step.PAN -> context.getString(R.string.practice_pan)
        Step.PINCH -> context.getString(R.string.practice_pinch)
        Step.DONE -> context.getString(R.string.practice_done)
    }

    private fun drawTextBlock(canvas: Canvas, text: String, top: Float, sizeSp: Float, color: Int, bold: Boolean) {
        textPaint.color = color
        textPaint.textSize = TypedValue.applyDimension(
            TypedValue.COMPLEX_UNIT_SP,
            sizeSp,
            resources.displayMetrics
        )
        textPaint.typeface = if (bold) Typeface.DEFAULT_BOLD else Typeface.DEFAULT
        val layout = StaticLayout.Builder.obtain(
            text,
            0,
            text.length,
            textPaint,
            width - dp(40f)
        ).setAlignment(Layout.Alignment.ALIGN_CENTER)
            .setLineSpacing(dp(4f).toFloat(), 1f)
            .build()
        canvas.save()
        canvas.translate(dp(20f).toFloat(), top)
        layout.draw(canvas)
        canvas.restore()
    }

    private fun fingerDistance(event: MotionEvent): Float =
        distance(event.getX(0), event.getY(0), event.getX(1), event.getY(1))

    private fun distance(x1: Float, y1: Float, x2: Float, y2: Float): Float {
        val dx = x2 - x1
        val dy = y2 - y1
        return sqrt(dx * dx + dy * dy)
    }

    private fun dp(value: Float): Int = TouchTheme.dp(context, value)
}
