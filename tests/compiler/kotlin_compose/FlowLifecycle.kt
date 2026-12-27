package probe

import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.compose.LocalLifecycleOwner
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.StateFlow

@Composable
fun sleepFlows(
    running: StateFlow<Boolean>,
    nights: () -> Flow<List<String>>,
    goals: () -> Flow<Int>,
    read: (Boolean, List<String>, Int, Lifecycle.State) -> Unit,
) {
    val recording by running.collectAsStateWithLifecycle()
    val history by remember { nights() }.collectAsStateWithLifecycle(emptyList())
    val goal by remember { goals() }.collectAsStateWithLifecycle(480)
    val lifecycle = LocalLifecycleOwner.current.lifecycle
    val state by lifecycle.currentStateFlow.collectAsStateWithLifecycle(minActiveState = Lifecycle.State.CREATED)
    read(recording, history, goal, state)
}
