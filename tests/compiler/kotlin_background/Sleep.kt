package xyz.waozi.sleep

import android.app.Application
import android.content.Context
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import kotlinx.coroutines.*

class Probe : Application() {
    val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)
    val store: Store = Store()
}
val Context.app get() = applicationContext as Probe
fun now() = 500L
data class Night(val start: Long, val end: Long, val tags: String) {
    fun minutes() = (end - start) / 60000L
}
class MainActivity
data class Wake(val id: Int, val minute: Int, val days: Int, val label: String, val vibrate: Boolean) {
    fun next(stamp: Long) = stamp + 60000L
}
val timeFormat = DateTimeFormatter.ofPattern("HH:mm")
fun clock(ms: Long) = Instant.ofEpochMilli(ms).atZone(ZoneId.systemDefault()).toLocalTime()
fun day(ms: Long) = Instant.ofEpochMilli(ms).atZone(ZoneId.systemDefault()).toLocalDate()
fun duration(minutes: Long) = "${minutes / 60}h ${minutes % 60}m"
class Store {
    suspend fun records(): List<Night> = emptyList()
    suspend fun enabled(): List<Wake> = emptyList()
    suspend fun latest(): Night? = null
    suspend fun importNights(nights: List<Night>) {
        val night = nights[0]
        println("${night.tags}:${night.start}:${night.end}")
    }
}
fun main() {
    Probe().configureAuto(true)
}

// Lost folder access must prevent both document operations.
fun writeDiary(output: Any, rows: List<Night>) { error("unexpected document write") }
fun verifyDiary(input: Any, rows: List<Night>): Int = error("unexpected document verification")
