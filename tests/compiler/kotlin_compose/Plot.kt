package probe

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Spacer
import androidx.compose.ui.draw.drawWithCache
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.unit.dp

@Composable
fun plot() {
    Canvas(Modifier.fillMaxWidth().height(90.dp)) {
        val color = Color(0xFF6750A4)
        val end = Offset(size.width * .9f, size.height * .25f)
        drawLine(
            color = color.copy(alpha = .5f),
            start = Offset(size.width * .1f, size.height * .75f),
            end = end,
            strokeWidth = 1.5.dp.toPx(),
            cap = StrokeCap.Round
        )
        drawCircle(color = color, radius = 3.dp.toPx(), center = end)
        drawRect(
            color = color,
            topLeft = Offset(size.width * .05f, size.height * .1f),
            size = Size(size.width * .9f, size.height * .8f),
            style = Stroke(width = 1.dp.toPx())
        )
        val halfCell = (Offset(20f, 0f) + Offset(0f, 20f)) / 2f
        drawLine(color, center - halfCell, center + halfCell)
        for (ring in 1..3) {
            drawCircle(color.copy(alpha = .6f / ring), size.height * (.25f + ring * .125f))
        }
        for (i in 0 until 2) {
            val point = center + Offset(size.width * (.125f + .125f * (i % 2)), i * 4f)
            drawLine(color, point - Offset(1f, 0f), point + Offset(1f, 0f))
        }
    }
}

@Composable
fun movementPlot(id: Int, select: (Float, Int) -> Unit) {
    Canvas(Modifier.fillMaxWidth().height(110.dp)
        .pointerInput(id) { detectTapGestures { select(it.x, size.width) } }
        .pointerInput(id) { detectHorizontalDragGestures { change, _ -> select(change.position.x, size.width) } }
        .semantics { contentDescription = "Movement chart" }) {
        drawCircle(Color(0xFFFFFFFF), 2.dp.toPx(), center)
    }
}

@Composable
fun cachedPlot(key: Int, built: (Int) -> Unit) {
    val cursor = remember { mutableIntStateOf(0) }
    Spacer(Modifier.fillMaxWidth().height(100.dp)
        .pointerInput(key) { detectTapGestures { tap -> cursor.value = tap.x.toInt() } }
        .drawWithCache {
            built(key)
            val middle = size.height / 2
            onDrawBehind {
                drawCircle(Color(0xFF6750A4), 2.dp.toPx(), Offset(cursor.value.toFloat(), middle))
            }
        })
}

@Composable
fun stagePalette(index: Int) {
    val colors = listOf(0xfff2a275, 0xffffcf87, 0xffffaebc)
    val ink = Color(colors[index])
    Canvas(Modifier.fillMaxWidth().height(16.dp)) {
        drawRect(ink)
    }
}

data class Sample(val at: Long, val db: Int)

@Composable
fun sampleChart(start: Long) {
    val levels by remember { mutableStateOf(listOf<Sample>(Sample(start + 25L, -48))) }
    val values = listOf(6, 12, 18)
    val low = values.minOf { it }
    val high = values.maxOf { it }
    Canvas(Modifier.fillMaxWidth().height(100.dp)) {
        for ((at, db) in levels) {
            val x = size.width * ((at - start).toFloat() / 100L).coerceIn(0f, 1f)
            drawLine(Color.Blue, Offset(x, size.height), Offset(x, size.height * (-db / 96f)))
        }
        fun position(i: Int) = Offset(size.width * i / 2f,
            size.height * ((high - values[i]).toFloat() / (high - low)))
        values.indices.forEach { i ->
            if (i > 0) drawLine(Color.Blue, position(i - 1), position(i))
        }
        values.forEachIndexed { i, value ->
            if (i > 0) drawCircle(Color.Blue, 2f, Offset(values[i - 1].toFloat(),
                size.height * (high + 3 - value) / (high - low + 6)))
        }
    }
}
