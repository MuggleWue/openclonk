package org.openclonk.app

import android.app.Activity
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.ColorSpace
import android.graphics.ImageDecoder
import android.graphics.Matrix
import android.media.ExifInterface
import android.net.Uri
import android.os.Build
import android.provider.MediaStore
import android.util.Log
import java.io.File
import java.io.IOException
import kotlin.concurrent.thread
import kotlin.math.max

/**
 * Lets the player choose a picture from the photo library, for C4ImagePicker.cpp.
 *
 * The system shows the library and hands over only the chosen picture, so no permission is needed. The picture is
 * turned upright, scaled down and stored as a PNG file, so the engine need not know the formats of photos.
 */
class PicturePicker(private val activity: Activity) {
    companion object {
        const val REQUEST_PICTURE = 7342
        private const val MAX_SIZE = 1024
        private const val CANCELED = ""
        private const val FAILED = "!"
    }

    // null while the player is choosing
    private var result: String? = null

    // Pictures of earlier requests are ignored.
    private var request = 0

    /** Called by the engine's thread. */
    fun start() {
        synchronized(this) {
            result = null
            ++request
        }
        activity.runOnUiThread {
            if (!open(photoPicker()) && !open(anyPicture())) finish(request, FAILED)
        }
    }

    /** Called by the engine's thread: path of the picture, or one of the constants above. */
    @Synchronized
    fun takeResult(): String? = result.also { result = null }

    private fun photoPicker(): Intent? =
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            Intent(MediaStore.ACTION_PICK_IMAGES).setType("image/*")
        } else {
            null
        }

    private fun anyPicture(): Intent =
        Intent(Intent.ACTION_GET_CONTENT).setType("image/*").addCategory(Intent.CATEGORY_OPENABLE)

    @Suppress("DEPRECATION")
    private fun open(intent: Intent?): Boolean {
        if (intent == null) return false
        return try {
            activity.startActivityForResult(intent, REQUEST_PICTURE)
            true
        } catch (e: Exception) {
            Log.w("OpenClonk", "Could not open the photo library", e)
            false
        }
    }

    @Synchronized
    private fun finish(forRequest: Int, value: String) {
        if (forRequest == request) result = value
    }

    fun onActivityResult(resultCode: Int, data: Intent?) {
        val current = synchronized(this) { request }
        val uri = data?.data
        if (resultCode != Activity.RESULT_OK || uri == null) {
            finish(current, CANCELED)
            return
        }
        // Pictures in a cloud are downloaded now, which takes a while.
        thread(name = "PicturePicker") {
            val value = try {
                val target = File(activity.cacheDir, "picture$current.png")
                target.outputStream().use { output ->
                    if (!load(uri).compress(Bitmap.CompressFormat.PNG, 100, output)) throw IOException("Could not store picture")
                }
                target.absolutePath
            } catch (e: Exception) {
                Log.e("OpenClonk", "Could not load picture", e)
                FAILED
            } catch (e: OutOfMemoryError) {
                Log.e("OpenClonk", "Picture is too large", e)
                FAILED
            }
            finish(current, value)
        }
    }

    private fun load(uri: Uri): Bitmap {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            return ImageDecoder.decodeBitmap(ImageDecoder.createSource(activity.contentResolver, uri)) { decoder, info, _ ->
                decoder.allocator = ImageDecoder.ALLOCATOR_SOFTWARE
                decoder.setTargetColorSpace(ColorSpace.get(ColorSpace.Named.SRGB))
                val size = max(info.size.width, info.size.height)
                if (size > MAX_SIZE) {
                    decoder.setTargetSize(
                        max(1, info.size.width * MAX_SIZE / size),
                        max(1, info.size.height * MAX_SIZE / size)
                    )
                }
            }
        }
        val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        open(uri).use { BitmapFactory.decodeStream(it, null, bounds) }
        val options = BitmapFactory.Options().apply {
            inSampleSize = 1
            while (max(bounds.outWidth, bounds.outHeight) / inSampleSize > 2 * MAX_SIZE) inSampleSize *= 2
        }
        val bitmap = open(uri).use { BitmapFactory.decodeStream(it, null, options) }
            ?: throw IOException("Could not decode picture")
        val matrix = Matrix()
        when (open(uri).use { ExifInterface(it).getAttributeInt(ExifInterface.TAG_ORIENTATION, ExifInterface.ORIENTATION_NORMAL) }) {
            ExifInterface.ORIENTATION_ROTATE_90 -> matrix.postRotate(90f)
            ExifInterface.ORIENTATION_ROTATE_180 -> matrix.postRotate(180f)
            ExifInterface.ORIENTATION_ROTATE_270 -> matrix.postRotate(270f)
        }
        val size = max(bitmap.width, bitmap.height)
        if (size > MAX_SIZE) matrix.postScale(MAX_SIZE.toFloat() / size, MAX_SIZE.toFloat() / size)
        return Bitmap.createBitmap(bitmap, 0, 0, bitmap.width, bitmap.height, matrix, true)
    }

    private fun open(uri: Uri) =
        activity.contentResolver.openInputStream(uri) ?: throw IOException("Could not open picture")
}
