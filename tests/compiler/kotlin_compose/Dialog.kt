package probe

import androidx.compose.foundation.layout.Column
import androidx.compose.material3.AlertDialog as Prompt
import androidx.compose.runtime.*

@Composable
fun goalDialog(tick: (Int) -> Unit) {
    Prompt(
        onDismissRequest = { tick(0) },
        title = { tick(remember { 1 }) },
        text = { Column { tick(remember { 2 }) } },
        confirmButton = { tick(remember { 4 }) },
        dismissButton = { tick(remember { 3 }) },
    )
}
