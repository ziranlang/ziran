package probe

import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember

fun outside(): Int = counter(1) {}

@Composable
fun event(): () -> Unit = { counter(1) {} }

@Composable
fun initializer(): Int = remember { counter(1) {} }
