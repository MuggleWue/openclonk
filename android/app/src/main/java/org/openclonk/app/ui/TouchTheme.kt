package org.openclonk.app.ui

import android.app.Dialog
import android.content.Context
import android.content.res.ColorStateList
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.ColorDrawable
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.RippleDrawable
import android.provider.Settings
import android.view.Gravity
import android.view.MotionEvent
import android.view.ViewGroup
import android.view.Window
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.ScrollView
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
    val Specular = 0x66FFFFFF.toInt()
    val SpecularSoft = 0x2FFFFFFF.toInt()
    val Shadow = 0x38070B12.toInt()

    const val PanelCornerDp = 24f
    const val ButtonCornerDp = 16f
    const val TouchTargetDp = 52f

    private var regularTypeface: Typeface? = null
    private var boldTypeface: Typeface? = null

    fun uiTypeface(context: Context, bold: Boolean = false): Typeface {
        val cached = if (bold) boldTypeface else regularTypeface
        if (cached != null) return cached
        val loaded = try {
            Typeface.createFromAsset(context.assets, if (bold) "menu/Inter-Bold.ttf" else "menu/Inter.ttf")
        } catch (_: Exception) {
            if (bold) Typeface.DEFAULT_BOLD else Typeface.DEFAULT
        }
        if (bold) boldTypeface = loaded else regularTypeface = loaded
        return loaded
    }

    fun dp(context: Context, value: Float): Int =
        (value * context.resources.displayMetrics.density).roundToInt()

    fun motionDuration(context: Context, durationMs: Long): Long {
        val scale = Settings.Global.getFloat(
            context.contentResolver,
            Settings.Global.ANIMATOR_DURATION_SCALE,
            1f
        )
        return if (scale <= 0f) 0L else durationMs
    }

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
            elevation = dp(context, 3f).toFloat()
            clipToOutline = true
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
            setTypeface(uiTypeface(context, bold))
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
            setTypeface(uiTypeface(context, !secondary))
            gravity = Gravity.CENTER
            minHeight = dp(context, if (secondary) TouchTargetDp else 60f)
            setPadding(dp(context, 18f), dp(context, 10f), dp(context, 18f), dp(context, 10f))
            isClickable = true
            isFocusable = true
            background = buttonBackground(context, secondary)
            elevation = dp(context, 2f).toFloat()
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
                        view.animate().scaleX(0.98f).scaleY(0.98f).setDuration(motionDuration(context, 80)).start()
                    MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL ->
                        view.animate().scaleX(1f).scaleY(1f).setDuration(motionDuration(context, 120)).start()
                }
                false
            }
        }

    fun showMessageDialog(context: Context, title: String, message: String) {
        val dialog = Dialog(context)
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE)
        val content = panel(context).apply {
            background = roundedBackground(context, PanelStrong, PanelCornerDp)
            val width = minOf(
                context.resources.displayMetrics.widthPixels - dp(context, 32f),
                dp(context, 560f)
            )
            layoutParams = ViewGroup.LayoutParams(width, ViewGroup.LayoutParams.WRAP_CONTENT)
        }
        content.addView(text(context, title, 24f, TextPrimary, true))
        content.addView(space(context, 16f))
        val messageScroll = ScrollView(context).apply {
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            )
        }
        val messageView = text(context, message, 16f, TextSecondary).apply {
            layoutParams = FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.WRAP_CONTENT
            )
        }
        messageScroll.addView(messageView)
        content.addView(messageScroll)
        content.addView(space(context, 20f))
        content.addView(button(context, context.getString(android.R.string.ok)) { dialog.dismiss() })
        dialog.setContentView(content)
        dialog.window?.apply {
            setBackgroundDrawable(ColorDrawable(Color.TRANSPARENT))
            setDimAmount(0.35f)
            navigationBarColor = BackgroundBottom
        }
        dialog.show()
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

    private fun mixColor(from: Int, to: Int, fraction: Float): Int {
        fun mix(a: Int, b: Int): Int = (a + (b - a) * fraction).roundToInt()
        return Color.argb(
            mix(Color.alpha(from), Color.alpha(to)),
            mix(Color.red(from), Color.red(to)),
            mix(Color.green(from), Color.green(to)),
            mix(Color.blue(from), Color.blue(to))
        )
    }

    private fun roundedBackground(context: Context, color: Int, radiusDp: Float): GradientDrawable =
        GradientDrawable(
            GradientDrawable.Orientation.TOP_BOTTOM,
            intArrayOf(
                mixColor(color, Color.WHITE, 0.10f),
                color,
                mixColor(color, 0x00000000, 0.16f)
            )
        ).apply {
            cornerRadius = dp(context, radiusDp).toFloat()
            setStroke(dp(context, 1f), Stroke)
        }
}
