package probe

import androidx.compose.foundation.lazy.*
import androidx.compose.material3.Scaffold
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

@Composable
fun scaffoldRows(alarms: List<Int>, bar: @Composable () -> Unit, render: @Composable (Int) -> Unit) {
    Scaffold(
        snackbarHost = { render(-1) },
        bottomBar = { bar() },
    ) { _ ->
        rows(alarms, render)
    }
}
