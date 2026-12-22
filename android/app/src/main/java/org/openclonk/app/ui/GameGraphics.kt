package org.openclonk.app.ui

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.util.Log
import android.view.View
import android.widget.FrameLayout
import android.widget.ImageView

object GameGraphics {
    private const val TAG = "OpenClonkGraphics"
    private const val ASSET_DIRECTORY = "menu"

    fun load(context: Context, asset: String): Bitmap? =
        try {
            context.assets.open("$ASSET_DIRECTORY/$asset").use { input ->
                BitmapFactory.decodeStream(input)
            }
        } catch (error: Exception) {
            Log.w(TAG, "Could not load menu graphic $asset", error)
            null
        }

    fun frame(
        context: Context,
        asset: String,
        frameWidth: Int,
        frameHeight: Int,
        frameIndex: Int
    ): Bitmap? {
        val sprite = load(context, asset) ?: return null
        val left = frameIndex * frameWidth
        if (frameIndex < 0 || left + frameWidth > sprite.width || frameHeight > sprite.height) {
            return sprite
        }
        return Bitmap.createBitmap(sprite, left, 0, frameWidth, frameHeight)
    }

    fun withBackground(context: Context, content: View): FrameLayout {
        val root = FrameLayout(context).apply {
            background = TouchTheme.screenBackground()
        }
        val image = ImageView(context).apply {
            scaleType = ImageView.ScaleType.CENTER_CROP
            setImageBitmap(load(context, "start-background.jpg"))
            importantForAccessibility = View.IMPORTANT_FOR_ACCESSIBILITY_NO
        }
        root.addView(
            image,
            FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT
            )
        )
        root.addView(
            View(context).apply {
                background = TouchTheme.screenOverlay()
                importantForAccessibility = View.IMPORTANT_FOR_ACCESSIBILITY_NO
            },
            FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT
            )
        )
        root.addView(
            content,
            FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT
            )
        )
        return root
    }
}
