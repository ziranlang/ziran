package xyz.waozi.sleep

import kotlinx.coroutines.*

private suspend fun prepare(ready: Deferred<Boolean>): Boolean =
    withTimeoutOrNull(20000) { ready.await() } == true

fun main() {
    val scope = CoroutineScope(SupervisorJob() + Dispatchers.Unconfined)
    val ready = CompletableDeferred<Boolean>()
    val ended = CompletableDeferred<Boolean>()
    val playback = scope.launch {
        println(prepare(ready))
        println(ended.isCompleted)
        println(ended.await())
        println(ended.await())
    }
    println(playback.isCompleted)
    println(ready.complete(true))
    println(ready.complete(false))
    println(ended.complete(false))
    println(playback.isCompleted)
    val failed = CompletableDeferred<Int>()
    scope.launch {
        try { println(failed.await()) }
        catch (e: IllegalStateException) { println(e.message) }
    }
    failed.completeExceptionally(IllegalStateException("stream failed"))
    val waiting = CompletableDeferred<Boolean>()
    val cancelled = scope.launch {
        try { prepare(waiting) } finally { println("cleanup $isActive") }
    }
    cancelled.cancel()
    println(cancelled.isCompleted)
    println(waiting.isActive)
    waiting.complete(true)
    scope.launch {
        println(withTimeoutOrNull(0L) { 5 })
        println(withTimeoutOrNull(20000L) { 6 })
    }
    val initial = CompletableDeferred(42)
    val root = Job()
    val child = CompletableDeferred<String>(root)
    scope.launch { println(initial.await()) }
    root.cancel()
    println(child.isCancelled)
    val duplicate = CompletableDeferred<Boolean>()
    scope.launch { println(duplicate.await()) }
    scope.launch { println(!duplicate.await()) }
    duplicate.complete(false)
    scope.cancel()
}
