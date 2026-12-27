package probe
import androidx.compose.runtime.*
import kotlin.coroutines.suspendCoroutine
@Composable
fun task(id: Int, log: (Int) -> Unit) {
    LaunchedEffect(id) {
        try {
            log(id)
            suspendCoroutine<Unit> { log(20) }
        } finally { log(-id) }
    }
}
@Composable
fun effectCount(id: Int): Int {
    val count by produceState<Int>(0, id) { value = id + 10 }
    return count
}
