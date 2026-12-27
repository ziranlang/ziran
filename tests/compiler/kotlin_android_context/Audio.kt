package xyz.waozi.sleep

import android.content.Context
import android.media.*
import android.os.Handler
import android.os.Looper
import java.util.concurrent.atomic.AtomicBoolean
import kotlinx.coroutines.*

// Exercise the same static PCM format as sonar without starting playback or input.
fun checkAudio(context: Context) {
    val manager = context.getSystemService(AudioManager::class.java)!!
    val encoding = AudioFormat.ENCODING_PCM_16BIT
    val rate = 48000
    val input = AudioRecord.getMinBufferSize(rate, AudioFormat.CHANNEL_IN_MONO, encoding)
    val output = AudioTrack.getMinBufferSize(rate, AudioFormat.CHANNEL_OUT_MONO, encoding)
    val track = AudioTrack.Builder().setAudioAttributes(AudioAttributes.Builder()
        .setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build())
        .setAudioFormat(AudioFormat.Builder().setEncoding(encoding).setSampleRate(rate)
            .setChannelMask(AudioFormat.CHANNEL_OUT_MONO).build())
        .setTransferMode(AudioTrack.MODE_STATIC).setBufferSizeInBytes(9600).build()
    try {
        val devices = manager.getDevices(AudioManager.GET_DEVICES_OUTPUTS)
        val speaker = devices.firstOrNull { it.type == AudioDeviceInfo.TYPE_BUILTIN_SPEAKER }
        require(speaker != null && track.setPreferredDevice(speaker))
        val notified = AtomicBoolean(false)
        val listener = AudioRouting.OnRoutingChangedListener { notified.set(true) }
        track.addOnRoutingChangedListener(listener, Handler(Looper.getMainLooper()))
        track.removeOnRoutingChangedListener(listener)
        require(track.state == AudioTrack.STATE_NO_STATIC_DATA)
        require(track.write(ShortArray(4802), 1, 4800) == 4800)
        require(track.state == AudioTrack.STATE_INITIALIZED)
        require(track.playState == AudioTrack.PLAYSTATE_STOPPED)
        require(track.setVolume(0f) == AudioTrack.SUCCESS)
        require(track.setLoopPoints(0, 4800, -1) == AudioTrack.SUCCESS)
    } finally { track.release() }
    checkStream(context, rate, encoding, output)
    val prefs = context.getSharedPreferences("audio_probe", Context.MODE_PRIVATE)
    require(prefs.edit().putInt("input", input).putInt("output", output)
        .putInt("mode", manager.mode).commit())
}

// Fill an actual stopped stream. Sleep must yield on a zero write, allowing a
// second coroutine on the same dispatcher to cancel it and release the track.
private fun checkStream(context: Context, rate: Int, encoding: Int, minimum: Int) {
    val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO.limitedParallelism(1))
    val full = CompletableDeferred<Boolean>()
    var released = false
    val writer = scope.launch {
        val track = AudioTrack.Builder().setAudioAttributes(AudioAttributes.Builder()
            .setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build())
            .setAudioFormat(AudioFormat.Builder().setEncoding(encoding).setSampleRate(rate)
                .setChannelMask(AudioFormat.CHANNEL_OUT_MONO).build())
            .setTransferMode(AudioTrack.MODE_STREAM).setBufferSizeInBytes(maxOf(4096, minimum)).build()
        try {
            val block = ShortArray(1024)
            require(track.write(block, 0, block.size, -1) == AudioTrack.ERROR_BAD_VALUE)
            var total = 0
            while (isActive) {
                transferPcm(block.size, rate) { offset, count ->
                    val n = track.write(block, offset, count, AudioTrack.WRITE_NON_BLOCKING)
                    if (n == 0) full.complete(total > 0 && track.playState == AudioTrack.PLAYSTATE_STOPPED)
                    total += n
                    n
                }
            }
        } finally {
            track.release()
            released = true
        }
    }
    scope.launch {
        val stalled = withTimeoutOrNull(5000L) { full.await() }
        writer.cancel()
        writer.join()
        val prefs = context.getSharedPreferences("audio_probe", Context.MODE_PRIVATE)
        require(prefs.edit().putBoolean("cancelled", stalled == true && writer.isCancelled && released).commit())
    }
}
