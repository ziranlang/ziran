package probe

import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.lifecycle.compose.LifecycleStartEffect
import kotlinx.coroutines.flow.StateFlow

@Composable
fun audioLifecycle(
    folder: String,
    enabled: Boolean,
    busy: StateFlow<Boolean>,
    problem: StateFlow<String?>,
    checkPermission: (Boolean) -> Unit,
    stop: (String) -> Unit,
    read: (Boolean, String?) -> Unit,
) {
    val active by busy.collectAsState()
    val message by problem.collectAsState()
    LifecycleStartEffect(folder, enabled) {
        checkPermission(enabled)
        onStopOrDispose {}
    }
    LifecycleStartEffect(folder) {
        onStopOrDispose { stop(folder) }
    }
    read(active, message)
}
