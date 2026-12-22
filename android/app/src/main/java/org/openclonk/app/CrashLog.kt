package org.openclonk.app

import android.content.Context
import java.io.File
import java.io.FileOutputStream
import java.io.PrintWriter
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

object CrashLog {
    @Volatile
    private var activeFile: File? = null
    private val writeLock = Any()

    fun install(context: Context) {
        val current = Thread.getDefaultUncaughtExceptionHandler()
        if (current is Handler) return
        Thread.setDefaultUncaughtExceptionHandler(Handler(context.applicationContext, current))
    }

    fun setActiveFile(file: File) {
        activeFile = file
    }

    private class Handler(
        private val context: Context,
        private val previous: Thread.UncaughtExceptionHandler?
    ) : Thread.UncaughtExceptionHandler {
        override fun uncaughtException(thread: Thread, throwable: Throwable) {
            try {
                val timestamp = SimpleDateFormat("yyyy-MM-dd HH:mm:ss.SSS", Locale.US).format(Date())
                synchronized(writeLock) {
                    val file = activeFile ?: File(context.filesDir, "user/OpenClonk.log")
                    file.parentFile?.mkdirs()
                    FileOutputStream(file, true).bufferedWriter(Charsets.UTF_8).use { writer ->
                        writer.append("\n[Android runtime crash] ").append(timestamp).append('\n')
                        writer.append("Thread: ").append(thread.name).append('\n')
                        writer.append("Exception: ").append(throwable.javaClass.name).append(": ")
                            .append(throwable.message ?: "").append('\n')
                        val printer = PrintWriter(writer)
                        throwable.printStackTrace(printer)
                        printer.flush()
                    }
                }
            } catch (_: Throwable) {
            } finally {
                previous?.uncaughtException(thread, throwable)
            }
        }
    }
}
