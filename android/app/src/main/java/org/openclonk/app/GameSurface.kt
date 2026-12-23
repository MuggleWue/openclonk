package org.openclonk.app

import android.content.Context
import android.graphics.Insets
import android.os.Build
import android.view.SurfaceHolder
import android.view.View
import android.view.WindowInsets
import org.libsdl.app.SDLSurface

/** Tells the engine which edges of the screen are covered, see C4Window::GetSafeInsets. */
class GameSurface(context: Context) : SDLSurface(context) {
    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
        super.surfaceChanged(holder, format, width, height)
        // SDL forgets the insets when it switches to full screen. After folding, the notch is elsewhere.
        requestApplyInsets()
    }

    // SDL also counts the strips where the system listens for swipes. Menus may lie there: only notches and
    // visible system bars cover something.
    override fun onApplyWindowInsets(v: View, insets: WindowInsets): WindowInsets {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) return super.onApplyWindowInsets(v, insets)
        val covered = WindowInsets.Builder(insets)
            .setInsets(WindowInsets.Type.systemGestures(), Insets.NONE)
            .setInsets(WindowInsets.Type.mandatorySystemGestures(), Insets.NONE)
            .setInsets(WindowInsets.Type.tappableElement(), Insets.NONE)
            .build()
        super.onApplyWindowInsets(v, covered)
        return insets
    }
}
