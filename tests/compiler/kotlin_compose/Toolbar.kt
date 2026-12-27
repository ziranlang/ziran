package probe

import androidx.compose.foundation.layout.padding
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.IconButton
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch

@Composable
fun toolbar(enabled: Boolean, onClick: () -> Unit) {
    IconButton(onClick = onClick, enabled = enabled) { Text("+") }
    HorizontalDivider(Modifier.padding(vertical = 8.dp), thickness = 2.dp, color = Color.Red)
    HorizontalDivider()
}

@Composable
fun eventScope(label: String, log: (String) -> Unit) {
    val scope = rememberCoroutineScope()
    TextButton(onClick = {
        scope.launch(Dispatchers.Unconfined) {
            try {
                log(label)
                delay(60000L)
                log("late")
            } finally {
                log("cancelled $label")
            }
        }
    }) { Text(label) }
}
