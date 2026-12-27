package probe

import androidx.compose.runtime.*

@Composable
private fun slot(value: Int = 4, content: @Composable (Int) -> Int): Int = content(value)

@Composable
private fun wrap(content: @Composable () -> Int): Int = content()

@Composable
fun displayed(bump: Int): Int = wrap {
    slot { n ->
        val baseline = remember { n + bump }
        baseline + bump
    }
}
