package probe

import androidx.compose.runtime.*

@Composable
fun counter(key: Int, onClick: (() -> Unit) -> Unit): Int {
    var count by remember(key) { mutableIntStateOf(key) }
    val enabled = remember { mutableStateOf(true) }
    onClick {
        if (enabled.value) count++
        enabled.value = !enabled.value
    }
    return count
}

@Composable
fun screen(page: Int, onClick: (() -> Unit) -> Unit): Int {
    return counter(page, onClick)
}
