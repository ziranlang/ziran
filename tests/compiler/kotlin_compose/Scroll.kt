package probe

import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp

// CalendarAlarms lead times and events, with distinct offsets to expose swapped states.
@Composable
fun calendarScroll() {
    Column {
        val leads = rememberScrollState(17)
        val events = rememberScrollState(initial = 31)
        Row(
            Modifier.fillMaxWidth().horizontalScroll(leads).padding(8.dp),
            horizontalArrangement = Arrangement.spacedBy(4.dp)
        ) {}
        Column(
            Modifier.safeDrawingPadding().imePadding().padding(6.dp)
                .verticalScroll(events).fillMaxWidth().padding(24.dp)
        ) {}
    }
}
