package xyz.waozi.sleep

import android.content.Context
import java.io.File
import java.io.IOException
import java.io.RandomAccessFile

internal fun checkRecordings(context: Context) {
    val dir = File(context.noBackupFilesDir, "heart")
    val log = File(dir, "42.csv")
    require(!log.discardPartialRow())
    val stream = HeartStream()
    require(stream.record(1000L, HeartMeasurement(67, emptyList()), log))
    log.appendText("2000,7")
    stream.interrupt()
    require(stream.record(3000L, HeartMeasurement(71, emptyList()), log))
    require(log.readText() == "1000,67\n3000,71,resume\n")
    require(log.parentFile == dir)
    val levels = dir.resolve("levels")
    require(dir.levels().isEmpty())
    levels.writeText("4,-90\r\nbad\n5,-80\r6,-70\n")
    require(dir.levels() == listOf(SoundLevel(4L, -90), SoundLevel(5L, -80), SoundLevel(6L, -70)))
    val temp = dir.resolve("10.part")
    temp.writeText("ñ")
    require(temp.length() == 2L)
    require(temp.renameTo(dir.resolve("10.wav")))
    require(dir.clips().single().nameWithoutExtension == "10")
    RandomAccessFile(log, "r").use { file ->
        file.seek(file.length())
        require(file.read() == -1)
        var rejected = false
        try { file.setLength(0L) } catch (e: IOException) { rejected = true }
        require(rejected)
    }
    require(dir.resolve("10.wav").delete())
    require(levels.delete())
    val night = Heart.read(context, Night(42L, 4042L))
    require(night.points == listOf(HeartPoint(1000L, 67), HeartPoint(3000L, 71)))
    require(night.startsSegment(1))
    require(chartIndices(night, 4000L, 1) == listOf(0, 1))
    val clips = File(context.noBackupFilesDir, "noise")
    val noise = NoiseLog(clips, -40)
    val samples = ShortArray(frameSamples) { if (it % 2 == 0) Short.MIN_VALUE else Short.MAX_VALUE }
    noise.add(2000L, samples)
    noise.add(2100L, ShortArray(frameSamples))
    noise.close()
    require(clips.clips().single().length() == 6444L)
    require(!clips.resolve("2000.part").exists())
    require(clips.levels() == listOf(SoundLevel(2000L, 0)))
    checkSnoreClip(File(context.noBackupFilesDir, "snore"))
}

private fun checkSnoreClip(dir: File) {
    val start = 1700000000123L
    val noise = NoiseLog(dir, -35)
    // A 100 Hz square wave has odd harmonics. One silent frame bridges the burst.
    val wave = ShortArray(frameSamples) { if (it % 160 < 80) 8000 else -8000 }
    val silent = ShortArray(frameSamples)
    val high = ShortArray(frameSamples) { if (it % 2 == 0) 8000 else -8000 }
    noise.add(start, high)
    for (i in 1..7) {
        noise.add(start + i * 100L, if (i == 3 || i > 5) silent else wave)
    }
    noise.close()
    val file = dir.clips().single()
    require(file.length() == 25644L)
    require(file.snoreCandidates() == listOf(SnoreCandidate(start + 100, 500)))
    file.writeText("RIFF")
    var rejected = false
    try { file.snoreCandidates() } catch (e: IOException) { rejected = true }
    require(rejected)
    require(file.delete())
}
