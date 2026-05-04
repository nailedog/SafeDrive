package com.example.esp32_test

import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Network
import android.os.Handler
import android.os.HandlerThread
import java.io.ByteArrayOutputStream
import java.io.InputStream
import java.net.HttpURLConnection
import java.net.URL
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicReference

class MjpegStreamReader(network: Network?) {

    private val network = network

    @Volatile var isRunning = false
    private var currentConnection: HttpURLConnection? = null

    // Single-slot frame buffer: parser always writes the freshest bitmap,
    // dropping any unprocessed one, so rendering never shows a stale frame.
    private val latestFrame = AtomicReference<Bitmap?>(null)
    private val renderPending = AtomicBoolean(false)

    private var renderThread: HandlerThread? = null
    private var renderHandler: Handler? = null

    fun start(url: String, onFrame: (Bitmap) -> Unit, onError: (Exception) -> Unit) {
        isRunning = true

        renderThread = HandlerThread("mjpeg-render").also {
            it.start()
            renderHandler = Handler(it.looper)
        }

        val thread = Thread {
            try {
                val connection = openConnection(url)
                currentConnection = connection
                val inputStream = connection.inputStream ?: throw Exception("No response body")
                parseStream(inputStream, onFrame)
                if (isRunning) onError(Exception("Stream ended"))
            } catch (e: Exception) {
                if (isRunning) onError(e)
            } finally {
                currentConnection?.disconnect()
                currentConnection = null
            }
        }
        thread.isDaemon = true
        thread.name = "mjpeg-parse"
        thread.start()
    }

    private fun parseStream(input: InputStream, onFrame: (Bitmap) -> Unit) {
        val frameBuffer = ByteArrayOutputStream(65536)
        val readBuf = ByteArray(16384) // larger buffer → fewer syscalls
        var prev = 0
        var inJpeg = false

        while (isRunning) {
            val n = input.read(readBuf)
            if (n < 0) break

            for (i in 0 until n) {
                val curr = readBuf[i].toInt() and 0xFF

                if (!inJpeg) {
                    if (prev == 0xFF && curr == 0xD8) {
                        inJpeg = true
                        frameBuffer.reset()
                        frameBuffer.write(0xFF)
                        frameBuffer.write(0xD8)
                    }
                } else {
                    frameBuffer.write(curr)
                    if (prev == 0xFF && curr == 0xD9) {
                        val bytes = frameBuffer.toByteArray()
                        frameBuffer.reset()
                        inJpeg = false
                        val bmp = BitmapFactory.decodeByteArray(bytes, 0, bytes.size)
                        if (bmp != null) {
                            // Drop the previous unprocessed frame; keep only the freshest
                            val old = latestFrame.getAndSet(bmp)
                            old?.recycle()
                            // Post one render task at a time — parser never waits on rendering
                            if (renderPending.compareAndSet(false, true)) {
                                renderHandler?.post {
                                    renderPending.set(false)
                                    val frame = latestFrame.getAndSet(null) ?: return@post
                                    onFrame(frame)
                                }
                            }
                        }
                    }
                }
                prev = curr
            }
        }
    }

    private fun openConnection(url: String): HttpURLConnection {
        val connection = (network?.openConnection(URL(url)) ?: URL(url).openConnection()) as HttpURLConnection
        connection.connectTimeout = 8_000
        connection.readTimeout = 0
        connection.useCaches = false
        connection.setRequestProperty("Cache-Control", "no-cache")
        connection.setRequestProperty("Connection", "close")
        connection.connect()
        if (connection.responseCode !in 200..299) {
            throw Exception("HTTP ${connection.responseCode}")
        }
        return connection
    }

    fun stop() {
        isRunning = false
        currentConnection?.disconnect()
        currentConnection = null
        renderThread?.quitSafely()
        renderThread = null
        renderHandler = null
        latestFrame.getAndSet(null)?.recycle()
    }
}
