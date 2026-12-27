package probe

import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.TextButton
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.text.input.VisualTransformation

@Composable
fun destination(value: String, webhook: Boolean, reveal: Boolean, edit: (String) -> Unit, toggle: () -> Unit) {
    OutlinedTextField(value, { edit(it) }, Modifier.fillMaxWidth(), singleLine = true,
        label = { Box {} },
        keyboardOptions = KeyboardOptions(keyboardType = if (webhook) KeyboardType.Password else KeyboardType.Ascii),
        visualTransformation = if (webhook && !reveal) PasswordVisualTransformation() else VisualTransformation.None,
        trailingIcon = if (webhook) {{ TextButton(toggle) { Box {} } }} else null)
}
