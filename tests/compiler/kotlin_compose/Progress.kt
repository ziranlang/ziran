package probe

import androidx.compose.foundation.layout.*
import androidx.compose.material3.*
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.semantics.*
import androidx.compose.ui.unit.dp

@Composable
fun steps(count: Int) {
    val mint = Color(0xFF00FF00)
    val done = count >= 9
    LinearProgressIndicator(progress = { count / 9f }, modifier = Modifier.fillMaxWidth(), color = mint)
    FilledTonalButton(onClick = {}, enabled = !done,
        modifier = Modifier.heightIn(min = 56.dp).semantics {
            if (done) stateDescription = "Completed"
        },
        colors = ButtonDefaults.filledTonalButtonColors(disabledContainerColor = mint.copy(alpha = .12f))) {
        Text("Nine")
    }
}
