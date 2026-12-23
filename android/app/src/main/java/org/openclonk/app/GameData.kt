package org.openclonk.app

import android.content.Context
import android.util.Log
import java.io.File
import java.io.FileOutputStream
import java.util.zip.ZipInputStream

/** The packed game data in the APK, and its copy in the app-private storage the engine reads. */
object GameData {
    private const val ARCHIVE = "game-data.zip"
    private const val VERSION = "game-data.version"

    fun isCurrent(context: Context): Boolean {
        val stamp = stampFile(context)
        val version = version(context)
        return version.isNotEmpty() && stamp.exists() && stamp.readText().trim() == version
    }

    /** Extracts the archive to filesDir/game/ when stale. */
    @Synchronized
    fun extract(context: Context) {
        if (isCurrent(context)) return
        val stamp = stampFile(context)
        stamp.delete()
        val outDir = File(context.filesDir, "game")
        outDir.deleteRecursively()
        outDir.mkdirs()
        val outRoot = outDir.canonicalPath + File.separator
        ZipInputStream(context.assets.open(ARCHIVE).buffered()).use { zip ->
            while (true) {
                val entry = zip.nextEntry ?: break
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
            }
        }
        stamp.writeText(version(context))
        Log.i("OpenClonk", "Game data extracted to ${outDir.absolutePath}")
    }

    private fun stampFile(context: Context) = File(context.filesDir, "game-data.stamp")

    private fun version(context: Context): String = try {
        context.assets.open(VERSION).bufferedReader().use { it.readText() }.trim()
    } catch (e: Exception) {
        ""
    }
}
