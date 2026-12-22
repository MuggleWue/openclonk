package org.openclonk.app

import android.os.Bundle
import android.util.Log
import android.widget.RelativeLayout
import org.libsdl.app.SDLActivity
import java.io.File
import java.io.FileOutputStream
import java.util.zip.ZipEntry
import java.util.zip.ZipInputStream
import java.util.zip.ZipOutputStream

/**
 * OpenClonk Android entry point.
 *
 * The game engine itself is native C++ (libmain.so, built from the
 * repository root via src/main/cpp/CMakeLists.txt). This activity is only
 * the app shell: it extracts the packed game data from the APK assets on
 * first start and tells the engine where its app-private data directories
 * are. Touch input is handled inside the engine (C4TouchGestures).
 */
class MainActivity : SDLActivity() {
    private var touchControls: TouchControlsOverlay? = null

    companion object {
        const val EXTRA_START_SCREEN = "org.openclonk.app.extra.START_SCREEN"
        const val EXTRA_NATIVE_MENU = "org.openclonk.app.extra.NATIVE_MENU"
        const val EXTRA_TOUCH_PRACTICE = "org.openclonk.app.extra.TOUCH_PRACTICE"
        private const val PRACTICE_PLAYER_CORE = "[Player]\nName=Touch\n\n[Preferences]\nColor=2\nColorDw=0\nMouse=1\nControlSet=TouchPractice\n"
        private val ENGINE_SCREENS = setOf("main", "scen", "netscen", "net", "mods", "options", "plrsel", "about")

        fun buildArguments(
            base: String,
            startScreen: String?,
            nativeMenu: Boolean = false,
            touchPractice: Boolean = false
        ): Array<String> {
            val arguments = mutableListOf(
                "--user-data-path=$base/user/",
                "--system-data-path=$base/game/"
            )
            if (startScreen != null && startScreen in ENGINE_SCREENS) {
                arguments += "--startup"
                arguments += startScreen
            }
            if (nativeMenu) arguments += "--android-native-menu"
            if (touchPractice) {
                arguments += "--fullscreen"
                arguments += "$base/game/Tutorials.ocf/TouchPractice.ocs"
                arguments += "$base/user/TouchPractice.ocp"
            }
            return arguments.toTypedArray()
        }

        internal fun refreshPracticePlayer(playerFile: File) {
            playerFile.parentFile?.mkdirs()
            ZipOutputStream(FileOutputStream(playerFile)).use { output ->
                output.putNextEntry(ZipEntry("Player.txt"))
                output.write(PRACTICE_PLAYER_CORE.toByteArray(Charsets.UTF_8))
                output.closeEntry()
            }
        }
    }

    override fun getLibraries(): Array<String> = arrayOf("SDL3", "main")

    override fun getArguments(): Array<String> =
        buildArguments(
            filesDir.absolutePath,
            intent.getStringExtra(EXTRA_START_SCREEN),
            intent.getBooleanExtra(EXTRA_NATIVE_MENU, false),
            intent.getBooleanExtra(EXTRA_TOUCH_PRACTICE, false)
        )

    override fun onCreate(savedInstanceState: Bundle?) {
        // Extract before super.onCreate(), which starts the native thread.
        extractGameData()
        val touchPractice = intent.getBooleanExtra(EXTRA_TOUCH_PRACTICE, false)
        if (touchPractice) ensurePracticePlayer()
        super.onCreate(savedInstanceState)
        if (touchPractice) {
            val overlay = TouchControlsOverlay(this) { returnToStartFromPractice() }
            touchControls = overlay
            mLayout.addView(
                overlay,
                RelativeLayout.LayoutParams(
                    RelativeLayout.LayoutParams.MATCH_PARENT,
                    RelativeLayout.LayoutParams.MATCH_PARENT
                )
            )
        }
    }

    override fun onPause() {
        touchControls?.releaseAll()
        super.onPause()
    }

    override fun onDestroy() {
        touchControls?.releaseAll()
        super.onDestroy()
    }

    @Suppress("DEPRECATION")
    override fun onBackPressed() {
        if (intent.getBooleanExtra(EXTRA_TOUCH_PRACTICE, false)) {
            returnToStartFromPractice()
        } else {
            super.onBackPressed()
        }
    }

    private fun returnToStartFromPractice() {
        touchControls?.releaseAll()
        AppNavigation.returnToStart(this)
    }

    private fun ensurePracticePlayer() {
        refreshPracticePlayer(File(filesDir, "user/TouchPractice.ocp"))
    }

    /** Extracts assets/game-data.zip to filesDir/game/ when stale. */
    private fun extractGameData() {
        val stampFile = File(filesDir, "game-data.stamp")
        val currentStamp = readAssetText("game-data.version").trim()
        if (currentStamp.isNotEmpty() && stampFile.exists() &&
            stampFile.readText().trim() == currentStamp
        ) {
            return // already extracted
        }
        val outDir = File(filesDir, "game")
        outDir.deleteRecursively()
        outDir.mkdirs()
        val outRoot = outDir.canonicalPath + File.separator
        assets.open("game-data.zip").use { input ->
            ZipInputStream(input).use { zip ->
                var entry = zip.nextEntry
                while (entry != null) {
                    val outFile = File(outDir, entry.name)
                    // Reject entries that would escape the target directory.
                    require(outFile.canonicalPath.startsWith(outRoot)) {
                        "Rejected game data entry: ${entry.name}"
                    }
                    if (entry.isDirectory) {
                        outFile.mkdirs()
                    } else {
                        outFile.parentFile?.mkdirs()
                        FileOutputStream(outFile).use { out -> zip.copyTo(out) }
                    }
                    zip.closeEntry()
                    entry = zip.nextEntry
                }
            }
        }
        stampFile.writeText(currentStamp)
        Log.i("OpenClonk", "Game data extracted to ${outDir.absolutePath}")
    }

    private fun readAssetText(name: String): String = try {
        assets.open(name).bufferedReader().use { it.readText() }
    } catch (e: Exception) {
        ""
    }
}
