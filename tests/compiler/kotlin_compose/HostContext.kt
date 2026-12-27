package probe

import android.content.Context
import androidx.compose.runtime.Composable
import androidx.compose.ui.platform.LocalContext

@Composable
private fun nestedContext(): Context = LocalContext.current

@Composable
fun hostContext(): Context = nestedContext()
