package probe

import androidx.compose.runtime.*
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.update

enum class Route { LOCAL, REMOTE }

object Reports {
    val latest = MutableStateFlow<Map<Route, String>>(emptyMap())
}

@Composable
fun remoteMessage(flow: StateFlow<Map<Route, String>>): String {
    val messages by flow.collectAsState()
    return messages[Route.REMOTE] ?: "missing"
}

@Composable
fun report(register: ((Int) -> Unit) -> Unit): String {
    val messages by Reports.latest.collectAsState()
    register { step ->
        val route = if (step == 2) Route.REMOTE else Route.LOCAL
        if (step == 3) Reports.latest.update { it - route }
        else Reports.latest.update { it + (route to if (step == 1) "saved" else "sent") }
    }
    val local = messages[Route.LOCAL] ?: "missing"
    val remote = remoteMessage(Reports.latest)
    return "$local/$remote"
}
