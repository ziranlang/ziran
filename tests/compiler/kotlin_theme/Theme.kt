package probe

import androidx.compose.foundation.shape.*
import androidx.compose.material3.*
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.*
import androidx.compose.ui.text.font.*
import androidx.compose.ui.unit.*

private val night = Color(0xff0a1023)
private val pearl = Color(0xfff6f4ff)
private val base = Typography()
private val changed = Typography(
    titleLarge = base.titleLarge.copy(fontWeight = FontWeight.SemiBold, letterSpacing = (-.5).sp),
    titleMedium = base.titleMedium.copy(fontWeight = FontWeight.SemiBold, fontSize = 18.sp),
    bodyLarge = base.bodyLarge.copy(fontSize = 15.sp, lineHeight = 22.sp, letterSpacing = 0.sp),
    labelLarge = base.labelLarge.copy(fontWeight = FontWeight.SemiBold, letterSpacing = 0.sp),
)

private fun primaryColor(tick: () -> Boolean) = if (tick()) Color(0xffabcdef) else Color(0xff000000)

@Composable
fun inspectDefaults(tick: () -> Boolean, read: (Any, Any, Any, Any, Any, Any, Any) -> Unit) {
    val tinted = darkColorScheme(primary = primaryColor(tick))
    read(darkColorScheme(), tinted, Shapes(), base, Color.White, Color.Black, Color.Transparent)
}

@Composable
private fun NightTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = darkColorScheme(
            primary = Color(0xffc5baff), surfaceTint = Color(0xff8de5d3),
            onPrimary = Color(0xff211846), primaryContainer = Color(0xff403768), onPrimaryContainer = pearl,
            secondary = Color(0xff8de5d3), onSecondary = night, secondaryContainer = Color(0xff393558),
            onSecondaryContainer = pearl, tertiary = Color(0xffffcd9e), onTertiary = night,
            background = night, onBackground = pearl, surface = Color(0xff171f39), onSurface = pearl,
            onSurfaceVariant = Color(0xffb6bed8), surfaceVariant = Color(0xff303957),
            outline = Color(0xff818bab), surfaceContainerLowest = night,
            surfaceContainerLow = Color(0xff11192e), surfaceContainer = Color(0xff171f39),
            surfaceContainerHigh = Color(0xff202946),
            surfaceContainerHighest = Color(0xff303957), outlineVariant = Color(0xff394462),
        ),
        typography = changed,
        shapes = Shapes(small = RoundedCornerShape(14.dp), medium = RoundedCornerShape(18.dp),
            large = RoundedCornerShape(24.dp), extraLarge = RoundedCornerShape(28.dp)),
        content = content,
    )
}

@Composable
fun inspect(read: (Any, Any, Any) -> Unit) {
    NightTheme { read(MaterialTheme.colorScheme, MaterialTheme.typography, MaterialTheme.shapes) }
}
