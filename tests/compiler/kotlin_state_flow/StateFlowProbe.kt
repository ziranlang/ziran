package xyz.waozi.sleep

import kotlin.coroutines.Continuation
import kotlin.coroutines.EmptyCoroutineContext
import kotlin.coroutines.resume
import kotlin.coroutines.startCoroutine
import kotlin.coroutines.suspendCoroutine
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.update

private var pending: Continuation<Int>? = null

private fun observe(flow: StateFlow<Int>, slow: Boolean) {
    val work: suspend () -> Unit = {
        flow.collect { value ->
            println("$slow saw $value")
            if (slow && value == 1) {
                val stamp = suspendCoroutine<Int> { pending = it }
                println("resumed $stamp")
            }
        }
    }
    work.startCoroutine(object : Continuation<Unit> {
        override val context = EmptyCoroutineContext
        override fun resumeWith(result: Result<Unit>) {
            result.getOrThrow()
            println("unexpected completion")
        }
    })
}

internal data class Status(val label: String, val level: Int)

fun main() {
    val difference = MutableStateFlow(0)
    observe(difference, true)
    difference.value = 1
    observe(difference, false)
    difference.value = 1
    difference.update { it + 1 }
    difference.update { current -> current + 1 }
    difference.update { it }
    pending!!.resume(42)
    println(difference.compareAndSet(2, 9))
    println(difference.compareAndSet(3, 4))
    println(difference.value)

    val problem = MutableStateFlow<String?>(null)
    val view: kotlinx.coroutines.flow.StateFlow<String?> = problem
    println(view.value)
    problem.value = "offline"
    println(view.value)
    problem.value = null
    println(view.value)

    val status = MutableStateFlow(Status("ready", 7))
    println(status.compareAndSet(Status("ready", 7), Status("busy", 8)))
    println(status.value.label)
    val results = MutableStateFlow<Map<String, String>>(emptyMap())
    results.update { it + ("alarm" to "sent") }
    val snapshot = results.value
    results.update { it + ("alarm" to "done") }
    println(snapshot.getValue("alarm"))
    println(results.value.getValue("alarm"))
    results.update { it - "alarm" }
    println(results.value.size)
}
