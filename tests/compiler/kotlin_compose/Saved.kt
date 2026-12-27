package probe

import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable

@Composable
fun savedFields(id: Int, register: (() -> Unit) -> Unit): String {
    var page by rememberSaveable { mutableIntStateOf(0) }
    var query by rememberSaveable(id) { mutableStateOf("") }
    var editing by rememberSaveable { mutableStateOf<Long?>(null) }
    register {
        page++
        query = "sleep"
        editing = 12345L
    }
    return "$page/$query/$editing"
}
