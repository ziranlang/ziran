package probe

import androidx.compose.foundation.layout.*
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.ui.unit.dp
import androidx.compose.ui.graphics.Color
import androidx.compose.material3.TextButton as Action
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.FilledTonalButton
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier

@Composable
fun actions(enabled: Boolean, tick: (Int) -> Unit) {
    Action(onClick = { tick(10) }, enabled = enabled) {
        Column(Modifier.fillMaxWidth()) { tick(remember { 1 }) }
    }
    Button({ tick(20) }, Modifier.fillMaxWidth(), shape = RoundedCornerShape(16.dp),
        colors = ButtonDefaults.buttonColors(containerColor = Color(0xffc5baff), contentColor = Color(0xff0a1023)),
        contentPadding = PaddingValues(4.dp)) { tick(remember { 2 }) }
    OutlinedButton({ tick(30) }, content = { tick(remember { 3 }) })
    FilledTonalButton({ tick(40) }) { tick(remember { 4 }) }
}
