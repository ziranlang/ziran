package probe

import androidx.compose.foundation.layout.*
import androidx.compose.material3.*
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.*

@Composable
fun dimensions(edge: () -> Int) {
    Row(Modifier.widthIn(max = 360.dp).fillMaxWidth().padding(vertical = 8.dp, horizontal = 12.dp)) {
        Column(Modifier.weight(1f).heightIn(min = 56.dp)) {
            Text("Sleep log", Modifier.padding(start = 6.dp, top = 8.dp), fontSize = 11.sp,
                letterSpacing = 1.6.sp, fontWeight = FontWeight.Bold)
        }
        Spacer(Modifier.width(12.dp))
        Box(Modifier.size(edge().dp))
        Box(Modifier.size(144.dp, 96.dp))
    }
}
