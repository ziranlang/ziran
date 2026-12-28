package probe

import androidx.compose.material3.*
import androidx.compose.runtime.*
import kotlinx.coroutines.*

@Composable
private fun Gate(required: Boolean = true, label: String, content: @Composable () -> Unit) {
    if (!required) return content()
    Text(label)
}

@Composable
fun messages(log: (String) -> Unit, act: ((Int) -> Unit) -> Unit) {
    val snack = remember { SnackbarHostState() }
    val scope = rememberCoroutineScope()
    var cancelled by remember { mutableStateOf<Job?>(null) }
    act { step ->
        when (step) {
            0 -> scope.launch(Dispatchers.Unconfined) { snack.showSnackbar("First"); log("first done") }
            1 -> cancelled = scope.launch(Dispatchers.Unconfined) {
                try { snack.showSnackbar(message = "Second") } finally { log("second left") }
            }
            2 -> cancelled?.cancel()
            3 -> snack.currentSnackbarData?.dismiss()
            4 -> scope.launch(Dispatchers.Unconfined) {
                val result = snack.showSnackbar("Saved", actionLabel = "Undo", withDismissAction = true,
                    duration = SnackbarDuration.Indefinite)
                log(if (result == SnackbarResult.ActionPerformed) "undone" else "dismissed")
            }
        }
    }
    Gate(label = "hidden", required = false) { Text("shown") }
    Gate(label = "blocked") { Text("content") }
    SnackbarHost(snack)
}
