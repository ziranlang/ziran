package xyz.waozi.sleep

import kotlinx.coroutines.*

fun main() {
    val root = SupervisorJob()
    val scope = CoroutineScope(root + Dispatchers.Unconfined)
    val waiting = scope.launch {
        try {
            println(isActive)
            currentCoroutineContext().ensureActive()
            ensureActive()
            delay(0L)
            delay(60000L)
            println("late")
        } finally {
            println("cleaned $isActive")
        }
    }
    println(waiting.isCompleted)
    waiting.cancel()
    println(waiting.isCancelled)
    println(waiting.isCompleted)
    root.cancel()
}
