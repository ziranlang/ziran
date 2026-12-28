package xyz.waozi.sleep

import kotlinx.coroutines.*

fun compute() = runBlocking {
    val ready = CompletableDeferred<Int>()
    val child = launch {
        delay(1)
        ready.complete(42)
        delay(60000)
        error("cancelled child ran")
    }
    val value = ready.await()
    child.cancelAndJoin()
    value
}

fun main() {
    println(compute())
    try {
        runBlocking { delay(1); error("failure") }
    } catch (e: IllegalStateException) {
        println(e.message)
    }
}
