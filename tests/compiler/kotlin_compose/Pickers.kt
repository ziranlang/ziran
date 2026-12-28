package probe

import android.app.DatePickerDialog
import android.app.TimePickerDialog
import android.content.Context
import androidx.compose.runtime.Composable
import androidx.compose.ui.platform.LocalContext

@Composable
fun pickers(log: (String) -> Unit) {
    val ctx = LocalContext.current
    TimePickerDialog(ctx, { _, h, m -> log("time ${h * 60 + m}") }, 22, 45, true).show()
    DatePickerDialog(
        ctx,
        { _, y, m, d -> log("date $y-${m + 1}-$d") },
        2026,
        11,
        27,
    )
        .show()
    TimePickerDialog(ctx, { _, _, _ -> log("left") }, 0, 0, false).show()
}
