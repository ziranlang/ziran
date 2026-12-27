package probe

import androidx.compose.runtime.*

@Composable
fun trends(register: ((Int) -> Unit) -> Unit, computed: () -> Unit): Int {
    var manual by remember { mutableStateOf(false) }
    var count by remember { mutableIntStateOf(3) }
    val readings = remember { mutableStateMapOf("night" to 7) }
    val current = remember { derivedStateOf {
        computed()
        if (manual) count else readings.getValue("night")
    } }
    val doubled by remember { derivedStateOf<Int> { current.value * 2 } }
    register { action ->
        when (action) {
            1 -> manual = !manual
            2 -> count++
            3 -> readings["night"] = 8
        }
    }
    return doubled + current.value
}
