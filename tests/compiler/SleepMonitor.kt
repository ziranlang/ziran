package xyz.waozi.sleep

// Exercise the same singleton, nested listener and reentrant lock structure as Heart.kt.
private object Monitor {
    private var active = 0

    @Synchronized fun start(id: Int) {
        stop()
        active = id
    }

    @Synchronized fun stop() {
        println(Thread.holdsLock(this))
        active = 0
    }

    fun receive(id: Int, value: Int?) = Listener(id).read(value)

    private class Listener(val id: Int) {
        private fun current(block: () -> Unit) = synchronized(Monitor) {
            if (active == id) block()
        }

        fun read(value: Int?) = current {
            println(Thread.holdsLock(Monitor))
            val reading = value ?: run {
                try { return@current } catch (e: Throwable) { throw IllegalStateException("caught") }
                finally { println("cleanup") }
            }
            if (reading == 0) {
                println("empty")
                return@current
            }
            if (reading < 0) throw IllegalStateException("invalid")
            println(reading)
        }
    }
}

fun main() {
    Monitor.start(2)
    Monitor.receive(1, 59)
    Monitor.receive(2, null)
    Monitor.receive(2, 0)
    Monitor.receive(2, 72)
    println(Thread.holdsLock(Monitor))
    try { Monitor.receive(2, -1) } catch (e: IllegalStateException) { println(e.message) }
    println(Thread.holdsLock(Monitor))
    Monitor.stop()
    Monitor.receive(2, 73)
}
