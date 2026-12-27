package probe

import androidx.compose.foundation.lazy.*
import androidx.compose.runtime.*

@Composable
private fun tick(): Int = remember { 1 }

@Composable
fun rows(alarms: List<Int>, render: @Composable (Int) -> Unit) {
    LazyColumn {
        item { render(tick()) }
        items(alarms, key = { it }, contentType = { "alarm" }) { alarm ->
            val time = if (alarm > 0) tick() else 0
            render(time)
        }
    }
}
