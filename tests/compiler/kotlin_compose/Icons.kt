package probe

import android.provider.Settings
import androidx.compose.foundation.layout.size
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.*
import androidx.compose.material3.Icon
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.unit.dp

@Composable
private fun emblem(image: ImageVector, tint: Color) {
    Icon(image, "Heart monitor", tint = tint, modifier = Modifier.size(23.dp))
}

@Composable
fun roundedIcons() {
    emblem(Icons.Rounded.Favorite, Color(0xFF8DE5D3))
    Icon(Icons.Rounded.Add, null)
    Icon(Icons.Rounded.Air, null)
    Icon(Icons.Rounded.Alarm, null)
    Icon(Icons.Rounded.AutoAwesome, null)
    Icon(Icons.Rounded.AutoGraph, null)
    Icon(Icons.Rounded.Bedtime, null)
    Icon(Icons.Rounded.CalendarMonth, null)
    Icon(Icons.Rounded.Check, null)
    Icon(Icons.Rounded.ChevronRight, null)
    Icon(Icons.Rounded.Close, null)
    Icon(Icons.Rounded.DeleteOutline, null)
    Icon(Icons.Rounded.Edit, null)
    Icon(Icons.Rounded.Favorite, null)
    Icon(Icons.Rounded.NightsStay, null)
    Icon(Icons.Rounded.Search, null)
    Icon(Icons.Rounded.Sell, null)
    Icon(Icons.Rounded.Settings, null)
    Icon(Icons.Rounded.Spa, null)
    Icon(Icons.Rounded.Star, null)
    Icon(Icons.Rounded.StarOutline, null)
    Icon(Icons.Rounded.Stop, null)
    Icon(Icons.Rounded.TrackChanges, null)
    Icon(Icons.Rounded.WaterDrop, null)
    Icon(Icons.Rounded.Waves, null)
    Icon(Icons.Rounded.WbSunny, null)
    Icon(Icons.Rounded.WbTwilight, null)
}
