package xyz.waozi.sleep

import kotlinx.coroutines.*
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock

private class Player {
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Unconfined)
    private val microphone = Mutex()
    private val ended = CompletableDeferred<Boolean>()
    private val label = "player"
    fun start() = scope.launch {
        try {
            microphone.withLock { capture(11) }
            ended.await()
        } finally {
            println("active $isActive")
            withContext(NonCancellable) {
                ensureActive()
                capture(12)
                println(ended.await())
            }
            println("after $isActive")
        }
    }
    fun finish() { ended.complete(true) }
    private fun CoroutineScope.capture(frame: Int) {
        ensureActive()
        println("$label $frame $isActive")
    }
}

fun main() {
    val player = Player()
    val playback = player.start()
    playback.cancel()
    println(playback.isCompleted)
    player.finish()
    println(playback.isCompleted)
}
