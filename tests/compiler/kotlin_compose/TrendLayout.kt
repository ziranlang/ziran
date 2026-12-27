package probe

import androidx.compose.foundation.layout.*
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier

@Composable
fun trendLayout(fraction: Float) {
    Box {
        Box(Modifier.matchParentSize())
        Box(Modifier.fillMaxWidth().fillMaxHeight(fraction))
    }
    Spacer(Modifier.fillMaxSize(fraction = fraction))
}
