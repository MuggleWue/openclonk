package org.openclonk.app

import android.content.Context
import android.content.Intent
import android.media.AudioManager
import android.net.wifi.WifiManager
import android.os.Bundle
import android.util.Log
import android.view.inputmethod.InputMethodManager
import android.widget.Toast
import org.libsdl.app.SDLActivity
import org.libsdl.app.SDLSurface
import java.io.File
import java.io.IOException

/**
 * OpenClonk Android entry point.
 *
 * The game engine itself is native C++ (libmain.so, built from the
 * repository root via src/main/cpp/CMakeLists.txt). This activity is only
 * the app shell: it tells the engine where its app-private data directories
 * are and saves the log to a place the player chooses. Touch input is handled inside the engine (C4TouchGestures).
 */
class MainActivity : SDLActivity() {
    private var pendingLogExport: File? = null
    private val picturePicker = PicturePicker(this)

    // Lets the search for games in the same Wi-Fi through. Held only while the game is visible.
    private var multicastLock: WifiManager.MulticastLock? = null

    companion object {
        private const val REQUEST_EXPORT_LOG = 7341

        // Sent by C4AbstractApp::UpdateTextInput
        private const val COMMAND_SHOW_KEYBOARD = 0x8000
        private val LOG_FILENAME = Regex("OpenClonk(?:[0-9]+)?\\.log")
        private val EXPORT_FILENAME = Regex("OpenClonk(?:[0-9]+)?(?:-Network)?\\.log")
    }

    override fun getLibraries(): Array<String> = arrayOf("SDL3", "main")

    override fun getArguments(): Array<String> = arrayOf(
        "--user-data-path=${filesDir.absolutePath}/user/",
        "--system-data-path=${filesDir.absolutePath}/game/"
    )

    // A text field has been tapped. SDL does not open the keyboard again if the player has closed it with the
    // keyboard's own button or a gesture, because it is not told about that. Does nothing if the keyboard is open.
    override fun onUnhandledMessage(command: Int, param: Any?): Boolean {
        if (command != COMMAND_SHOW_KEYBOARD) return super.onUnhandledMessage(command, param)
        val field = mTextEdit ?: return true
        field.requestFocus()
        (getSystemService(Context.INPUT_METHOD_SERVICE) as? InputMethodManager)?.showSoftInput(field, 0)
        return true
    }

    // Called by C4ImagePicker.cpp
    fun pickPicture() = picturePicker.start()
    fun pickedPicture(): String? = picturePicker.takeResult()

    // Called by C4Window::UpdateDisplayScale: the two displays of a foldable device can differ
    fun getDisplayScale(): Float = resources.displayMetrics.densityDpi / 160f

    override fun createSDLSurface(context: Context): SDLSurface = GameSurface(context)

    fun setActiveLogPath(path: String) {
        try {
            val source = File(path).canonicalFile
            val userDir = File(filesDir, "user").canonicalFile
            if (source.parentFile == userDir && LOG_FILENAME.matches(source.name)) {
                CrashLog.setActiveFile(source)
            }
        } catch (_: Exception) {
        }
    }

    @Suppress("DEPRECATION")
    fun exportLogFile(path: String): Boolean {
        val source = File(path).canonicalFile
        val userDir = File(filesDir, "user").canonicalFile
        if (source.parentFile != userDir || !EXPORT_FILENAME.matches(source.name) || !source.isFile) {
            return false
        }
        val intent = Intent(Intent.ACTION_CREATE_DOCUMENT).apply {
            type = "text/plain"
            putExtra(Intent.EXTRA_TITLE, source.name)
            addCategory(Intent.CATEGORY_OPENABLE)
        }
        return try {
            runOnUiThread {
                try {
                    pendingLogExport = source
                    startActivityForResult(intent, REQUEST_EXPORT_LOG)
                } catch (e: Exception) {
                    pendingLogExport = null
                    Log.e("OpenClonk", "Could not open log export dialog", e)
                    Toast.makeText(this, R.string.log_export_error, Toast.LENGTH_LONG).show()
                }
            }
            true
        } catch (e: Exception) {
            Log.e("OpenClonk", "Could not schedule log export", e)
            false
        }
    }

    @Suppress("DEPRECATION")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == PicturePicker.REQUEST_PICTURE) picturePicker.onActivityResult(resultCode, data)
        if (requestCode != REQUEST_EXPORT_LOG) return
        val source = pendingLogExport
        pendingLogExport = null
        if (resultCode != RESULT_OK || data?.data == null || source == null) return
        try {
            val output = contentResolver.openOutputStream(data.data!!, "w")
                ?: throw IOException("Could not open export target")
            source.inputStream().use { input ->
                output.use { destination -> input.copyTo(destination) }
            }
            Toast.makeText(this, R.string.log_export_success, Toast.LENGTH_LONG).show()
        } catch (e: Exception) {
            Log.e("OpenClonk", "Could not export log", e)
            Toast.makeText(this, R.string.log_export_error, Toast.LENGTH_LONG).show()
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        CrashLog.install(this)
        // StartActivity has done this, unless the system restores this activity directly.
        // It has to be finished before super.onCreate(), which starts the native thread.
        GameData.extract(this)
        super.onCreate(savedInstanceState)
        // The volume keys change the volume of the game even while nothing is playing
        volumeControlStream = AudioManager.STREAM_MUSIC
        multicastLock = (applicationContext.getSystemService(Context.WIFI_SERVICE) as? WifiManager)
            ?.createMulticastLock("OpenClonk")
            ?.apply { setReferenceCounted(false) }
    }

    override fun onStart() {
        super.onStart()
        try {
            multicastLock?.acquire()
        } catch (e: RuntimeException) {
            // Games in the Wi-Fi may not be found, everything else works.
            Log.w("OpenClonk", "Could not acquire multicast lock", e)
        }
    }

    override fun onStop() {
        multicastLock?.let { if (it.isHeld) it.release() }
        super.onStop()
    }
}
