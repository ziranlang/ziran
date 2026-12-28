package probe

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp

// Row n has height 30 + n % 3 * 20 and a color that names it, as Sleep's tabs do.
@Composable
fun lists(register: ((Int) -> Unit) -> Unit, log: (String) -> Unit) {
    var page by remember { mutableStateOf(0) }
    val scrolls = listOf(0, 1, 2).map { rememberLazyListState() }
    val shown = page
    register { step ->
        when {
            step >= 100 -> page = step - 100
            step >= 0 -> scrolls[shown].requestScrollToItem(step)
            else -> log("${scrolls[0].firstVisibleItemIndex} ${scrolls[1].firstVisibleItemIndex} ${scrolls[2].firstVisibleItemIndex}")
        }
    }
    Scaffold(bottomBar = { Box(Modifier.fillMaxWidth().height(40.dp).background(Color(0xff0000ff))) {} }) { padding ->
        LazyColumn(
            Modifier.fillMaxSize().background(Color(0xff202020)).padding(padding).consumeWindowInsets(padding),
            state = scrolls[shown],
            contentPadding = PaddingValues(16.dp, 10.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            item { Box(Modifier.fillMaxWidth().height(50.dp).background(Color(0xffffffff))) {} }
            // Settings: few cards, much taller than their first estimate, with short labels between.
            if (shown == 2) items((1..14).toList(), key = { it }) { n ->
                val high: Int = if (n % 2 == 0) 340 else 20
                val card: Int = 0xffff00 + n
                Box(Modifier.fillMaxWidth().height(high.dp).background(Color(0xff000000 + card))) {}
            } else items((1..60).toList(), key = { it }) { n ->
                val tall: Int = 30 + n % 3 * 20
                val color: Int = n * 1024 + shown * 0xff0000
                Box(Modifier.fillMaxWidth().height(tall.dp).background(Color(0xff000000 + color))) {}
            }
        }
    }
}

// Sleep's sheep: list literals of Int keep arithmetic on their items out of drawing offsets.
@Composable
fun stitches() = Canvas(Modifier.size(50.dp)) {
    fun at(x: Int, y: Int) = Offset(x * 2f, y * 2f)
    for (x in listOf(20, -3)) drawLine(Color.White, at(x - 3, 24), at(x + 3, 24), 2f)
}
