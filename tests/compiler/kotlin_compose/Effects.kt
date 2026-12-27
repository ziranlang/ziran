package probe
import androidx.compose.runtime.*
import androidx.lifecycle.compose.LifecycleResumeEffect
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
fun registration(id: Int, token: Int, log: (Int) -> Unit) {
    DisposableEffect(id, token) {
        val key = id * 100 + token
        log(key)
        onDispose { log(-key) }
    }
}
@Composable
fun effectCount(id: Int): Int {
    val count by produceState<Int>(0, id) { value = id + 10 }
    return count
}

@Composable
fun resumed(id: Int, log: (Int) -> Unit) {
    LifecycleResumeEffect(id) {
        log(id)
        onPauseOrDispose { log(-id) }
    }
}
