package probe

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember

@Composable
fun cardBox(content: @Composable ColumnScope.() -> Unit) {
    Column(content = content)
}

@Composable
fun cards(tick: (Int) -> Unit) {
    cardBox {
        val first = remember { 7 }
        tick(first)
        Column { tick(9) }
    }
}

@Composable
fun sensorColumn(tick: (Int) -> Unit) = androidx.compose.foundation.layout.Column {
    tick(remember { 42 })
}
