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
}
