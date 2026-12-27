package xyz.waozi.sleep

import kotlinx.coroutines.*

private suspend fun lights(gate: CompletableDeferred<Int>) = coroutineScope {
    val group = coroutineContext[Job]
    val values = listOf(1, 2, 3).map { id -> async {
        check(group != coroutineContext[Job])
        if (id == 1) gate.await() else id
    } }.awaitAll()
    values.joinToString("|")
}

fun main() {
    val scope = CoroutineScope(SupervisorJob() + Dispatchers.Unconfined)
    val gate = CompletableDeferred<Int>()
    val job = scope.launch {
        println(lights(gate))
        println(listOf<Deferred<Int>>().awaitAll().size)
        try {
            coroutineScope {
                async { error("rejected") }.await()
            }
        } catch (failure: IllegalStateException) {
            println(failure.message)
        }
        println(isActive)
    }
    println(job.isCompleted)
    gate.complete(7)
    println(job.isCompleted)
    val other = CompletableDeferred<Int>()
    val cancelled = scope.launch {
        try { lights(other) } finally { println("cancelled $isActive") }
    }
    cancelled.cancel()
    println(cancelled.isCompleted)
    val pending = CompletableDeferred<Int>()
    val failed = CompletableDeferred<Int>()
    val waiting = scope.launch {
        try { listOf(pending, failed).awaitAll() }
        catch (e: IllegalArgumentException) { println(e.message) }
    }
    failed.completeExceptionally(IllegalArgumentException("second"))
    println(waiting.isCompleted)
    pending.complete(42)
}
