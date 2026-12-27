package xyz.waozi.sleep

import kotlin.coroutines.Continuation
import kotlin.coroutines.EmptyCoroutineContext
import kotlin.coroutines.resume
import kotlin.coroutines.resumeWithException
import kotlin.coroutines.startCoroutine
import kotlin.coroutines.suspendCoroutine

private var pending: Continuation<Int>? = null

private suspend fun awaitValue(): Int = suspendCoroutine { continuation ->
    check(pending == null)
    pending = continuation
    println("suspended")
}

// Like Automation.test -> dispatch, the caller observes errors from suspended work.
private suspend fun dispatch(): Int {
    val first = awaitValue()
    println("first $first")
    val second = awaitValue()
    println("second $second")
    return first - second
}

private suspend fun test(): Int {
    try {
        val value = dispatch()
        println("returned $value")
        return value * 2
    } catch (error: IllegalArgumentException) {
        println("caught ${error.message}")
        throw error
    } finally {
        println("cleanup")
    }
}

private fun takePending(): Continuation<Int> {
    val continuation = checkNotNull(pending)
    pending = null
    return continuation
}

private fun runCase(failure: IllegalArgumentException?) {
    val reference: suspend () -> Int = ::test
    val work: suspend () -> Int = {
        val input: Int? = 1
        val value = try { input?.let { reference() * it } } finally { println("released") }
        value ?: 0
    }
    work.startCoroutine(object : Continuation<Int> {
        override val context = EmptyCoroutineContext

        override fun resumeWith(result: Result<Int>) {
            if (failure == null) {
                println("completed ${result.getOrThrow()}")
            } else {
                check(result.exceptionOrNull() === failure)
                println("failed ${failure.message}")
            }
        }
    })
    println("back after start")
    takePending().resume(7)
    println("back after first")
    val continuation = takePending()
    if (failure == null) {
        continuation.resume(3)
    } else {
        continuation.resumeWithException(failure)
    }
    println("back after second")
}

private class Sensor(val increment: Int) {
    suspend fun run(): Int {
        return sample(2, { next(increment) }, { value -> next(value) })
    }
    private suspend fun next(v: Int): Int = suspendCoroutine { it.resume(v + increment) }
    private suspend fun sample(times: Int, start: suspend () -> Int, move: suspend (Int) -> Int): Int {
        suspend fun read(): Int = next(increment)
        var sum = start()
        val data = List(times) { read() }
        repeat(times) { sum += move(data[it]) }
        return sum
    }
}
private fun sampleCase() {
    val work: suspend () -> Int = { val sensor = Sensor(3); sensor.run() }
    work.startCoroutine(object : Continuation<Int> {
        override val context = EmptyCoroutineContext
        override fun resumeWith(result: Result<Int>) { println(result.getOrThrow()) }
    })
}

fun main() {
    sampleCase()
    runCase(null)
    runCase(IllegalArgumentException("invalid destination"))
}
