package org.openclonk.app.ui

import android.content.Context
import android.content.res.ColorStateList
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.RippleDrawable
import android.view.Gravity
import android.view.MotionEvent
import android.widget.LinearLayout
import android.widget.Space
import android.widget.TextView
import kotlin.math.roundToInt

object TouchTheme {
    val BackgroundTop = 0xFF101822.toInt()
    val BackgroundBottom = 0xFF070B12.toInt()
    val Panel = 0x66182330.toInt()
    val PanelStrong = 0x80182330.toInt()
    val Button = 0x4D263747.toInt()
    val ButtonSecondary = 0x33202C3A.toInt()
    val Stroke = 0x774F46E5.toInt()
    val Accent = 0xFF8AB4FF.toInt()
    val TextPrimary = 0xFFF4F7FB.toInt()
    val TextSecondary = 0xFFB8C4D4.toInt()

    const val PanelCornerDp = 24f
    const val ButtonCornerDp = 16f
    const val TouchTargetDp = 52f

    fun dp(context: Context, value: Float): Int =
        (value * context.resources.displayMetrics.density).roundToInt()

    fun screenBackground(): GradientDrawable =
        GradientDrawable(
            GradientDrawable.Orientation.TOP_BOTTOM,
            intArrayOf(BackgroundTop, 0xFF182A3A.toInt(), BackgroundBottom)
        )

    fun screenOverlay(): GradientDrawable =
        GradientDrawable(
            GradientDrawable.Orientation.TOP_BOTTOM,
            intArrayOf(0x33101822.toInt(), 0x22182A3A.toInt(), 0x66070B12.toInt())
        )

    fun panel(context: Context): LinearLayout =
        LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER_HORIZONTAL
            background = roundedBackground(context, Panel, PanelCornerDp)
            setPadding(dp(context, 22f), dp(context, 24f), dp(context, 22f), dp(context, 24f))
        }

    fun text(
        context: Context,
        value: String,
        sizeSp: Float,
        color: Int = TextPrimary,
        bold: Boolean = false
    ): TextView =
        TextView(context).apply {
            text = value
            setTextColor(color)
            textSize = sizeSp
            setTypeface(typeface, if (bold) android.graphics.Typeface.BOLD else android.graphics.Typeface.NORMAL)
            setLineSpacing(dp(context, 4f).toFloat(), 1f)
        }

    fun space(context: Context, heightDp: Float): Space =
        Space(context).apply {
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                dp(context, heightDp)
            )
        }

    fun button(
        context: Context,
        value: String,
        secondary: Boolean = false,
        onClick: () -> Unit
    ): TextView =
        TextView(context).apply {
            text = value
            setTextColor(TextPrimary)
            textSize = if (secondary) 16f else 18f
            gravity = Gravity.CENTER
            minHeight = dp(context, if (secondary) TouchTargetDp else 60f)
            setPadding(dp(context, 18f), dp(context, 10f), dp(context, 18f), dp(context, 10f))
            isClickable = true
            isFocusable = true
            background = buttonBackground(context, secondary)
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply {
                bottomMargin = dp(context, 12f)
            }
            setOnClickListener { onClick() }
            setOnTouchListener { view, event ->
                when (event.actionMasked) {
                    MotionEvent.ACTION_DOWN ->
                        view.animate().scaleX(0.98f).scaleY(0.98f).setDuration(80).start()
                    MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL ->
                        view.animate().scaleX(1f).scaleY(1f).setDuration(120).start()
                }
                false
            }
        }

    private fun buttonBackground(context: Context, secondary: Boolean): RippleDrawable {
        val radius = dp(context, ButtonCornerDp).toFloat()
        val content = roundedBackground(context, if (secondary) ButtonSecondary else Button, ButtonCornerDp)
        val mask = GradientDrawable().apply {
            cornerRadius = radius
            setColor(Color.WHITE)
        }
        return RippleDrawable(ColorStateList.valueOf(0x558AB4FF.toInt()), content, mask)
    }

    private fun roundedBackground(context: Context, color: Int, radiusDp: Float): GradientDrawable =
        GradientDrawable().apply {
            setColor(color)
            cornerRadius = dp(context, radiusDp).toFloat()
            setStroke(1, Stroke)
        }
}
