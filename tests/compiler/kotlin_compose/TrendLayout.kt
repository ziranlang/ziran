package probe

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.*
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.unit.*

@Composable
fun trendLayout(fraction: Float) {
    Box {
        Box(Modifier.matchParentSize())
        Box(Modifier.fillMaxWidth().fillMaxHeight(fraction))
    }
    Spacer(Modifier.fillMaxSize(fraction = fraction))
}

@Composable
fun bars(met: Boolean) {
    val dim = Color(0xFF6750A4)
    val tint = when (met) {
        true -> dim.copy(alpha = .12f)
        false -> dim.copy(alpha = .8f).copy(alpha = .2f)
    }
    Row(horizontalArrangement = Arrangement.spacedBy(if (met) 8.dp else 2.dp),
        verticalAlignment = Alignment.CenterVertically) {
        Box(Modifier.weight(1f).fillMaxHeight().background(tint, CircleShape)
            .semantics { contentDescription = "Wednesday" }) {
            Box(Modifier.fillMaxWidth().fillMaxHeight(.75f)
                .background(if (met) Color.White else Color.Black, CircleShape))
        }
    }
}

@Composable
fun gradients(met: Boolean) {
    Box(Modifier.aspectRatio(3f).clip(CircleShape).background(Brush.verticalGradient(
        if (met) listOf(Color.Green, Color.Blue) else listOf(Color.Black, Color.Red))))
    Box(Modifier.fillMaxSize().background(Brush.verticalGradient(
        0f to Color.Black, .5f to Color.Transparent, 1f to Color.White)))
}

@Composable
fun alarmDay(selected: Boolean, label: () -> String, size: () -> Int, edit: () -> Unit) {
    Row(Modifier.fillMaxWidth().clickable { edit() }.padding(2.dp)) {
        Box(
            Modifier.weight(1f).aspectRatio(1f).clip(CircleShape)
                .background(if (selected) Color.Green else Color.Black)
                .semantics {
                    contentDescription = label()
                    this.selected = selected
                }
                .clickable { edit() },
            contentAlignment = Alignment.Center,
        ) {}
        Box(Modifier.width(22.dp).semantics { contentDescription = label() }
            .height(size().dp).clip(CircleShape).background(Color.Blue)) {}
    }
}
