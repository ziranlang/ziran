package xyz.waozi.sleep

import kotlin.coroutines.Continuation
import kotlin.coroutines.EmptyCoroutineContext
import kotlin.coroutines.resume
import kotlin.coroutines.startCoroutine
import kotlin.coroutines.suspendCoroutine
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock

private val alarmLock = Mutex()
private var pending: Continuation<Int>? = null

private suspend fun change(id: Int): Int = alarmLock.withLock {
    println("start $id")
    if (id == 2) return@withLock -1
    if (id == 3) error("invalid alarm")
    val stamp = suspendCoroutine<Int> { pending = it }
    println("end $id $stamp")
    stamp
}

private fun dispatch(id: Int) {
    val work: suspend () -> Int = { change(id) }
    work.startCoroutine(object : Continuation<Int> {
        override val context = EmptyCoroutineContext
        override fun resumeWith(result: Result<Int>) {
            try { println(result.getOrThrow()) }
            catch (e: IllegalStateException) { println(e.message) }
        }
    })
}

fun main() {
    dispatch(1)
    dispatch(2)
    dispatch(3)
    dispatch(4)
    println(alarmLock.isLocked)
    println(alarmLock.tryLock())
    pending!!.resume(7)
    println(alarmLock.isLocked)
    pending!!.resume(9)
    println(alarmLock.isLocked)
    val gate: Mutex = Mutex(locked = true)
    gate.unlock()
    println(gate.tryLock(alarmLock))
    println(gate.holdsLock(alarmLock))
    try { gate.unlock(gate) } catch (e: IllegalStateException) { println("mismatch") }
    gate.unlock(alarmLock)
    println(gate.isLocked)
}
