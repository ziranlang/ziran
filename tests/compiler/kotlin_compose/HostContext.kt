package probe

import android.content.Context
import androidx.activity.compose.LocalActivity as WindowOwner
import androidx.compose.runtime.Composable
import androidx.compose.ui.platform.LocalContext

@Composable
private fun nestedContext(): Context {
    if (WindowOwner.current != null) error("ordinary context treated as activity")
    return LocalContext.current
}

@Composable
fun hostContext(): Context = nestedContext()
