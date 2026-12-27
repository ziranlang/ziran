package probe

import androidx.compose.foundation.layout.*
import androidx.compose.material3.*
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.semantics.*

@Composable
fun settings(active: Boolean, enabled: Boolean, toggle: (Boolean) -> Unit, update: (Float) -> Unit, save: () -> Unit) {
    Switch(active, toggle, Modifier.semantics { contentDescription = "Wake on movement" }, enabled = enabled)
    Slider(480f, update, valueRange = 240f..720f, steps = 31, enabled = enabled,
        modifier = Modifier.semantics { contentDescription = "Sleep goal" }, onValueChangeFinished = save)
    Row { Slider(.25f, update, Modifier.weight(1f)) }
    Slider(-40f, update, valueRange = -60f..-15f, steps = 8)
    Text("Goal", Modifier.semantics { liveRegion = LiveRegionMode.Polite })
    Checkbox(active, toggle, Modifier.semantics { contentDescription = "Light" }, enabled)
}
