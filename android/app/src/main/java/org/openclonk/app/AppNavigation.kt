package org.openclonk.app

import android.app.Activity
import android.content.Intent

object AppNavigation {
    fun returnToStart(activity: Activity) {
        val intent = Intent(activity, StartActivity::class.java).addFlags(
            Intent.FLAG_ACTIVITY_CLEAR_TOP or Intent.FLAG_ACTIVITY_SINGLE_TOP
        )
        activity.startActivity(intent)
        activity.finish()
    }
}
