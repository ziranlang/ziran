package probe

import androidx.compose.foundation.layout.*
import androidx.compose.material3.*
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.*

@Composable
fun destinations(page: Int, select: (Int) -> Unit) {
    NavigationBar(containerColor = Color(0xff11182d), tonalElevation = 0.dp) {
        listOf("Today", "Sleep log").forEachIndexed { index, title ->
            NavigationBarItem(selected = page == index, onClick = { select(index) },
                icon = { Box(Modifier.size(24.dp)) },
                label = { Text(title, maxLines = 1, fontSize = 11.sp) },
                colors = NavigationBarItemDefaults.colors(selectedIconColor = Color.Black,
                    indicatorColor = Color(0xffc5baff), selectedTextColor = Color.White,
                    unselectedTextColor = Color(0xffb6bed8)))
        }
    }
    FilterChip(page == 1, { select(2) }, { Text("Regularity") }, enabled = page != 0)
    androidx.compose.material3.TextButton({ select(3) }) { Text("Settings") }
}
