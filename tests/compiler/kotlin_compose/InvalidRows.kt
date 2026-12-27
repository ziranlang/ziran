package probe

import androidx.compose.foundation.lazy.*
import androidx.compose.runtime.*

@Composable
fun invalidRows(alarms: List<Int>) {
    LazyColumn {
        items(alarms, key = { remember { it } }, contentType = { remember { "alarm" } }) {}
    }
}
