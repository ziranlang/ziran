package xyz.waozi.sleep

import kotlinx.coroutines.*

private data class Sample(val start: Long, val end: Long = 0, val movement: String = "", val enabled: Boolean = true)

private object Motion {
    fun start(time: Long, onReady: () -> Unit, onMovement: (Int) -> Unit, onFailure: (String) -> Unit) {
        if (time < 0) onFailure("invalid") else {
            onReady()
            onMovement(9)
        }
    }
}

private class Tracker {
    val gate = CompletableDeferred<Boolean>()
    private var peak = 0
    private fun movement(value: Int) { peak += value }
    private fun begin(audio: Boolean, sonar: Boolean) { println("$audio $sonar") }
    private suspend fun save(sample: Sample) {
        check(gate.await())
        println("${sample.start} ${sample.end} ${sample.movement} ${sample.enabled}")
    }
    suspend fun track() {
        Motion.start(7, onReady = { begin(audio = false, sonar = true) },
            onMovement = ::movement, onFailure = { error(it) })
        val sample = Sample(7).also { save(it) }
        save(sample.copy(movement = peak.toString(), end = 15))
        listOf(sample).forEach { save(it.copy(enabled = false)) }
    }
}

fun main() {
    println(ByteArray(4).joinToString(","))
    println(ByteArray(6) { (it * 64).toByte() }.joinToString(","))
    val tracker = Tracker()
    val scope = CoroutineScope(SupervisorJob() + Dispatchers.Unconfined)
    val job = scope.launch { tracker.track() }
    println(job.isCompleted)
    tracker.gate.complete(true)
    println(job.isCompleted)
}
