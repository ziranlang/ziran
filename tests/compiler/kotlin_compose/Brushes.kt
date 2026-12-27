package probe

import androidx.compose.foundation.*
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.*
import androidx.compose.material3.*
import androidx.compose.runtime.Composable
import androidx.compose.ui.*
import androidx.compose.ui.draw.*
import androidx.compose.ui.graphics.*
import androidx.compose.ui.unit.dp

// tools/android_resources.py generates one of these for each bundled drawable.
internal val zxDrawable_quarters = zxImage("../../zx-image/view-three/quarters.webp")

private val night = Color(0xff0c1022)
private val panel = Color(0xff00ff00)

@Composable
private fun Card(content: @Composable ColumnScope.() -> Unit) {
    Column(
        Modifier.width(200.dp).height(100.dp).clip(RoundedCornerShape(24.dp))
            .background(Brush.linearGradient(listOf(Color(0xffff0000), panel)))
            .border(4.dp, Color(0xff0000ff), RoundedCornerShape(24.dp)).padding(18.dp),
        content = content,
    )
}

@Composable
private fun Sky() {
    Box(Modifier.width(200.dp).height(100.dp).clip(RoundedCornerShape(30.dp))
        .background(Brush.verticalGradient(listOf(Color(0xff292954), Color(0xff494983))))
    ) {
        Image(androidx.compose.ui.res.painterResource(R.drawable.quarters), null, Modifier.matchParentSize(),
            contentScale = androidx.compose.ui.layout.ContentScale.Crop, alignment = Alignment.CenterEnd)
        Box(Modifier.matchParentSize().background(Brush.verticalGradient(0f to Color(0x00000000), 1f to night)))
    }
}

@Composable
private fun Breath(color: Color) {
    Canvas(Modifier.width(200.dp).height(100.dp)) {
        val r = size.height * .4f
        drawCircle(Brush.radialGradient(listOf(color, Color(0xffffffff)), radius = r), r)
    }
}

@Composable
fun brushes() {
    Column(Modifier.width(200.dp).height(500.dp).background(Color(0xff000000))) {
        Card { Box(Modifier.fillMaxWidth().height(8.dp).background(Color(0xffffffff))) }
        Sky()
        Breath(Color(0xffff0000))
        Breath(Color(0xff0000ff))
        // Vertical padding adds to a later height without widening the box.
        Column(Modifier.fillMaxWidth().padding(top = 14.dp).height(20.dp)) {
            Box(Modifier.width(200.dp).height(20.dp).background(Color(0xff00ff00)))
        }
        Row(Modifier.fillMaxWidth().height(20.dp)) {
            Box(Modifier.weight(1f).height(20.dp).background(Color(0xffff0000)))
            Box(Modifier.weight(1f).height(20.dp).background(Color(0xff0000ff)))
        }
    }
}
