package openMapleClient

import OpenMapleClient.BuildConfig
import android.app.NativeActivity
import android.graphics.Rect
import android.os.Bundle
import android.view.KeyEvent
import android.view.WindowInsets
import android.view.WindowInsetsController
import java.io.File
import java.io.FileOutputStream
import java.net.HttpURLConnection
import java.net.URL

class MapleActivity : NativeActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        // NativeActivity starts native initialization inside super.onCreate(). Request the same
        // immersive state first, so the surface is not laid out with bars and resized immediately.
        applyImmersiveWindow()
        // Before super.onCreate(): that is where the native library is loaded and the render thread
        // that asks for glyphs begins. The release reader mmaps the zip, so it must be on disk first.
        if (!BuildConfig.DEBUG) {
            releaseDataZip()
            releaseHostIp()
        }
        NativeText.init(assets)
        super.onCreate(savedInstanceState)
    }

    // NativeActivity only forwards key codes, so an IME's committed non-ASCII text arrives as a
    // KEYCODE_UNKNOWN event whose String is dropped on the way to the native queue. Re-inject each
    // code point as a key with keycode Integer.MAX_VALUE and the code point in scanCode, which is
    // the shape GLFM's char callback listens for (see glfmSetCharFunc).
    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        if (!NativeInput.isActive() && event.keyCode == KeyEvent.KEYCODE_UNKNOWN
            && event.characters != null
        ) {
            val win = window ?: return super.dispatchKeyEvent(event)
            val s = event.characters
            var offset = 0
            while (offset < s.length) {
                val codepoint = s.codePointAt(offset)
                win.injectInputEvent(
                    KeyEvent(event.downTime, event.eventTime, KeyEvent.ACTION_DOWN,
                        Integer.MAX_VALUE, 0, 0, 0, codepoint)
                )
                offset += Character.charCount(codepoint)
            }
            return true
        }
        return super.dispatchKeyEvent(event)
    }

    override fun onPause() {
        // Started while the activity is still in the foreground: Android 12+ refuses a foreground
        // service launched from the background with ForegroundServiceStartNotAllowedException.
        if (!isFinishing) {
            try {
                KeepAliveService.start(this)
            } catch (e: RuntimeException) {
                android.util.Log.w("MapleActivity", "keepalive service start failed: $e")
            }
        }
        super.onPause()
    }

    override fun onResume() {
        super.onResume()
        KeepAliveService.stop(this)
    }

    override fun onDestroy() {
        KeepAliveService.stop(this)
        NativeInput.shutdown()
        super.onDestroy()
    }

    private fun applyImmersiveWindow() {
        // Ensure DecorView exists before obtaining the controller. Before attachment it records
        // the request in its pending controller and applies it when the window becomes visible.
        window.decorView.windowInsetsController?.apply {
            systemBarsBehavior = WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            hide(WindowInsets.Type.systemBars())
        }
    }

    // The release APK carries the Data tree as one STORE-only archive named "Data", released
    // as a file into the external files dir; nothing is unpacked. The asset is stored
    // uncompressed, so its file-descriptor length is the full size and serves as the version
    // stamp (available() is an int and would overflow past 2GB).
    private fun releaseDataZip() {
        val target = File(getExternalFilesDir(null), "Data")
        // A debug install on the same device leaves the loose "Data" directory here; a file
        // cannot replace it, so leave it alone and let the native side read the loose tree.
        if (target.isDirectory) {
            android.util.Log.w("MapleActivity", "loose Data directory present; skipping release")
            return
        }
        val fd = try {
            assets.openFd("Data")
        } catch (e: java.io.IOException) {
            // Release built without packaged Data (-PnoDataResources): keep whatever Data
            // directory or archive the device already has.
            android.util.Log.i("MapleActivity", "no packaged Data asset; using device resources")
            return
        }
        val want = fd.use { it.length }
        if (target.exists() && target.length() == want) return
        val tmp = File(target.parentFile, "Data.tmp")
        val t0 = System.nanoTime()
        assets.open("Data").use { input ->
            FileOutputStream(tmp).use { out -> input.copyTo(out, 1 shl 20) }
        }
        check(tmp.renameTo(target)) { "Data release failed" }
        android.util.Log.i("MapleActivity",
            "Data released: $want bytes in ${(System.nanoTime() - t0) / 1_000_000} ms")
        // Earlier releases kept the archive in the internal files dir, or next to the loose
        // tree under its old name.
        File(filesDir, "Data").delete()
        File(filesDir, "Data.tmp").delete()
        File(getExternalFilesDir(null), "data.zip").delete()
    }

    // The native connection code always reads hostip.txt from the external files dir. On release,
    // every launch refreshes it from the address published on the CDN; if that fails the existing
    // file is left alone, and a first install falls back to the copy bundled in the APK.
    private fun releaseHostIp() {
        val target = File(getExternalFilesDir(null), "hostip.txt")
        if (fetchHostIp(target)) return
        if (target.exists()) return
        assets.open("hostip.txt").use { input ->
            FileOutputStream(target).use { out -> input.copyTo(out) }
        }
        android.util.Log.i("MapleActivity", "hostip.txt released to ${target.absolutePath}")
    }

    // Runs on worker threads with short timeouts because onCreate() waits for them before the
    // native side reads the file; an unreachable CDN must not hang startup.
    private fun fetchHostIp(target: File): Boolean {
        // On mobile networks cdn.jsdelivr.net stalls or resolves to an unreachable Fastly edge
        // depending on DNS, and its branch URL is edge-cached for 12 hours anyway. The GitHub
        // contents API is reachable there and cached for only 60 seconds, so query both sources
        // at once and take the first valid address; the jsDelivr path purges its cache first.
        val githubUrl = "https://api.github.com/repos/danzoo/MapleClientAndroid/contents/ServerAddr?ref=main"
        val purgeUrl = "https://purge.jsdelivr.net/gh/danzoo/MapleClientAndroid/ServerAddr"
        val jsdelivrUrl = "https://cdn.jsdelivr.net/gh/danzoo/MapleClientAndroid/ServerAddr"
        val found = java.util.concurrent.atomic.AtomicReference<String>()
        val latch = java.util.concurrent.CountDownLatch(1)
        fun publish(body: String) {
            val addr = body.trim()
            if (addr.isNotEmpty() && addr.length <= 255 &&
                addr.matches(Regex("^[A-Za-z0-9._:\\[\\]%-]+$"))
            ) {
                if (found.compareAndSet(null, addr)) latch.countDown()
            } else {
                android.util.Log.w("MapleActivity", "hostip.txt rejected CDN content")
            }
        }
        val github = Thread({
            try {
                publish(requestText(githubUrl, 2500, 2500,
                    mapOf("Accept" to "application/vnd.github.raw")))
            } catch (e: Exception) {
                android.util.Log.w("MapleActivity", "hostip.txt GitHub fetch failed: $e")
            }
        }, "hostip-github")
        val jsdelivr = Thread({
            try {
                requestText(purgeUrl, 1200, 1200)
            } catch (e: Exception) {
                // Purge is best effort and can be rate limited; the fetch still runs.
            }
            try {
                // The native reader copies the file into a 256-byte buffer.
                publish(requestText(jsdelivrUrl, 3000, 2000))
            } catch (e: Exception) {
                android.util.Log.w("MapleActivity", "hostip.txt jsDelivr fetch failed: $e")
            }
        }, "hostip-jsdelivr")
        github.start()
        jsdelivr.start()
        latch.await(5500, java.util.concurrent.TimeUnit.MILLISECONDS)
        val addr = found.get() ?: return false
        try {
            val tmp = File(target.parentFile, "hostip.txt.tmp")
            tmp.writeText(addr)
            if (!tmp.renameTo(target)) {
                tmp.delete()
                android.util.Log.w("MapleActivity", "hostip.txt update rename failed")
                return false
            }
        } catch (e: Exception) {
            android.util.Log.w("MapleActivity", "hostip.txt write failed: $e")
            return false
        }
        android.util.Log.i("MapleActivity", "hostip.txt updated: $addr")
        return true
    }

    private fun requestText(
        url: String,
        connectMs: Int,
        readMs: Int,
        headers: Map<String, String> = emptyMap(),
    ): String {
        val conn = URL(url).openConnection() as HttpURLConnection
        try {
            conn.connectTimeout = connectMs
            conn.readTimeout = readMs
            conn.setRequestProperty("Cache-Control", "no-cache")
            for ((name, value) in headers) conn.setRequestProperty(name, value)
            if (conn.responseCode != HttpURLConnection.HTTP_OK) {
                throw java.io.IOException("HTTP ${conn.responseCode}")
            }
            return conn.inputStream.bufferedReader().use { it.readText() }
        } finally {
            conn.disconnect()
        }
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (!hasFocus) return
        val decor = window.decorView
        decor.post {
            // Immersive mode hides the bars but Android still keeps the bottom ~55px for the
            // swipe-up home gesture, which steals any touch stream that ends there — the quick
            // slot bar's second row lives in exactly that strip. Exempt it from gesture spying.
            decor.systemGestureExclusionRects =
                listOf(Rect(0, decor.height - 120, decor.width, decor.height))
        }
    }
}
