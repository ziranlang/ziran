package probe

import androidx.compose.foundation.layout.*
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.runtime.key

@Composable
fun overlay(content: @Composable BoxScope.() -> Unit) {
    Box(content = content)
}

@Composable
fun layers(tick: (Int) -> Unit) {
    overlay {
        Column { tick(remember { 1 }) }
        Box { tick(remember { 2 }) }
    }
}

@Composable
fun week(days: List<Int>, tick: (Int) -> Unit) {
    Row {
        days.forEachIndexed { i, value ->
            Column {
                Box { tick(remember(value) { i * 100 + value }) }
            }
        }
    }
}

@Composable
fun nights(ids: List<Int>, next: () -> Int, tick: (Int) -> Unit) {
    ids.forEach { id ->
        key(17, id) {
            tick(remember { next() })
        }
    }
}

@Composable
fun weekdays(tick: (Int) -> Unit) {
    Row { repeat(7) { i -> Box { tick(remember { i }) } } }
}
