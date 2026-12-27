package xyz.waozi.sleep

import kotlin.coroutines.Continuation
import kotlin.coroutines.resume
import kotlin.coroutines.suspendCoroutine
import kotlinx.coroutines.*

private var gate: Continuation<Int>? = null

private fun state(job: Job) {
    println("${job.isActive}/${job.isCancelled}/${job.isCompleted}")
}

private fun send(scope: CoroutineScope): Job = scope.launch {
    println("dispatch")
    launch {
        println("queued")
        val value = suspendCoroutine<Int> { gate = it }
        println("delivered $value")
    }
    println("submitted")
}

fun main() {
    val root = SupervisorJob()
    val scope = CoroutineScope(root + Dispatchers.Unconfined)
    val delivery = send(scope)
    delivery.invokeOnCompletion { println("finished ${it == null}") }
    val waiting = scope.launch {
        delivery.join()
        println("joined")
    }
    state(delivery)
    state(waiting)
    gate!!.resume(42)
    state(delivery)
    state(waiting)
    delivery.invokeOnCompletion { println("late ${it == null}") }

    val blocked = send(scope)
    blocked.invokeOnCompletion { println("cancelled ${it != null}") }
    blocked.cancel()
    state(blocked)
    gate!!.resume(7)
    state(blocked)
    state(root)
    val parent = Job(root)
    val child = Job(parent)
    println(parent.complete())
    state(parent)
    println(child.complete())
    state(parent)
    println(parent.complete())
    val failed = Job(root)
    println(failed.completeExceptionally(IllegalStateException("offline")))
    state(failed)
    state(root)
    root.cancel()
    state(root)
    val skipped = scope.launch { println("unexpected work") }
    state(skipped)
}
