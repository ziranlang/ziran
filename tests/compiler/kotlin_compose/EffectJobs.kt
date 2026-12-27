package probe

import androidx.compose.runtime.*
import kotlinx.coroutines.*

@Composable
fun watch(id: Int, log: (Int) -> Unit) {
    LaunchedEffect(id) {
        ensureActive()
        currentCoroutineContext().ensureActive()
        val job = coroutineContext[Job]
        if (job?.isActive == true) log(id)
        launch {
            try { delay(60000) } finally { if (!isActive) log(-id * 10) }
        }
        try { delay(60000) } finally { if (!isActive) log(-id) }
    }
    LaunchedEffect(id) {
        launch {
            try { delay(60000) } finally { if (!isActive) log(-id * 1000) }
        }
    }
    val produced by produceState(0, id) {
        ensureActive()
        value = id
        try { delay(60000) } finally { if (!isActive) log(-id * 100) }
    }
}
