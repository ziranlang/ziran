package probe

import android.content.Intent
import android.os.Bundle
import androidx.activity.ComponentActivity as Screen
import androidx.activity.compose.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.platform.LocalContext

class Launch : Screen() {
    private var incoming by mutableStateOf<Intent?>(null)

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        if (intent.action == "close") finish() else incoming = intent
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        incoming = intent
        setContent {
            val first by rememberSaveable { mutableStateOf(intent.action) }
            if (LocalContext.current != this) error("context")
            if (LocalActivity.current != this) error("activity")
            if (requireNotNull(androidx.activity.compose.LocalActivity.current) != this) error("qualified")
            BackHandler(enabled = incoming?.action == "show") { incoming = intent }
            if (incoming?.action == "search") {
                BackHandler { incoming = Intent("show") }
            }
            first + ":" + incoming?.action
        }
    }
}
