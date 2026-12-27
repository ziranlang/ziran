package probe

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp
import androidx.compose.material3.Scaffold
import androidx.compose.runtime.*

@Composable
private fun tick(): Int = remember { 1 }

@Composable
fun rows(alarms: List<Int>, padding: PaddingValues, render: @Composable (Int) -> Unit) {
    LazyColumn(
        Modifier.fillMaxSize().background(Brush.verticalGradient(listOf(Color.Black, Color.Blue)))
            .padding(padding).consumeWindowInsets(padding).imePadding(),
        contentPadding = PaddingValues(16.dp, 9.dp),
        verticalArrangement = Arrangement.spacedBy(7.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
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
    ) { padding ->
        rows(alarms, padding, render)
    }
}
