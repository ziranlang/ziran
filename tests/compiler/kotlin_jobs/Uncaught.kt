/* A failed launch below a supervisor ends the program with its error. */
import kotlinx.coroutines.*
fun main() {
    val scope = CoroutineScope(SupervisorJob() + Dispatchers.Unconfined)
    scope.launch {
        val quiet = async { delay(1); 7 }
        println(quiet.await())
        try { coroutineScope { launch { error("inner") } } } catch (e: IllegalStateException) { println("caught " + e.message) }
        delay(5)
        println("start")
        launch { error("loud") }
        delay(20)
        println("not reached")
    }
}
