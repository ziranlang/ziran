package xyz.waozi.sleep

import kotlinx.coroutines.*

private class Alarm(val due: Int)
private val Alarm.remaining get() = due - 5
private fun Alarm.next(after: Int = remaining) = after + 1
private suspend fun Alarm.fire() = withContext(NonCancellable) {
    next() + remaining
}
private suspend fun Alarm.reschedule(): Int {
    val remaining = 2
    return remaining + fire()
}

private fun Alarm.matches(query: String) = query == "wake"

private object Clock {
    fun next() = 99
}

fun main() {
    val scope = CoroutineScope(SupervisorJob() + Dispatchers.Unconfined)
    val alarm = Alarm(15)
    scope.launch { println(alarm.reschedule()) }
    scope.launch {
        listOf(alarm, alarm).forEach { println(it.reschedule()) }
        listOf(alarm, alarm).forEachIndexed { index, item -> println(index + item.reschedule()) }
    }
    println(Clock.next())
    println(alarm.matches("wake"))
    println("a-b_12".matches(Regex("[a-zA-Z0-9_-]+")))
    println("!abc".matches(Regex("[a-z]+")))
    println(alarm.next())
    scope.cancel()
}
