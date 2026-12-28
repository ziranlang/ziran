package xyz.waozi.sleep

import kotlinx.coroutines.*
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock

private val gate = Mutex()

// A cancelled waiter leaves the queue without taking the lock.
private fun queue() {
    val scope = CoroutineScope(SupervisorJob() + Dispatchers.Unconfined)
    val release = CompletableDeferred<Boolean>()
    scope.launch { gate.withLock { release.await(); println("first") } }
    val second = scope.launch {
        try { gate.withLock { println("second") } } finally { println("second left") }
    }
    scope.launch { gate.withLock { println("third") } }
    second.cancel()
    println(second.isCancelled)
    release.complete(true)
    println(gate.isLocked)
}

fun main() {
    queue()
    // Membership must not build a list with two billion entries.
    val picked = kotlin.random.Random.nextInt(1, Int.MAX_VALUE)
    println("${Int.MIN_VALUE} ${Int.MAX_VALUE} ${picked in 1 until Int.MAX_VALUE}")
    println(kotlin.random.Random.Default.nextInt(5, 6))
    val end = 9
    println("${9 in 0 until end} ${8 in 0 until end} ${9 !in 0 until end}")
}
