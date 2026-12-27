package probe

import androidx.compose.foundation.layout.*
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp

@Composable
fun stripes(vertical: Boolean, label: () -> String) {
    val size = Modifier.size(144.dp, 96.dp).semantics {
        contentDescription = label()
    }
    if (vertical) Row(size) {} else Column(modifier = size) {}
    Box(size)
}
