package probe

import androidx.compose.foundation.layout.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color

@Composable
fun privacy(tick: (Int) -> Unit) {
    MaterialTheme {
        Surface(Modifier.fillMaxSize()) {
            Column {
                Card(colors = CardDefaults.cardColors(containerColor = Color(0xff171f39))) {
                    tick(remember { 9 })
                }
                Button({ tick(11) }) { tick(remember { 10 }) }
            }
        }
    }
}

@Composable
fun monitorItem(select: () -> Unit) {
    ListItem(headlineContent = { Box {} }, supportingContent = { Box {} },
        trailingContent = { TextButton(select) { Box {} } })
}
