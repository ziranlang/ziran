package probe

import android.content.Context
import android.content.Intent
import android.os.Bundle
import androidx.activity.ComponentActivity as Screen
import androidx.activity.compose.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.platform.LocalContext

val Context.app
    get() = applicationContext

fun Context.appOwner(): Context = app

class Launch : Screen() {
    private var incoming by mutableStateOf<Intent?>(null)

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        if (intent.action == "awake") {
            window.addFlags(128)
            window.clearFlags(1)
        }
        if (intent.action == "close") finish() else incoming = intent
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        if (app !== application || appOwner() !== application) error("context extension")
        val app = this
        if (app !== this) error("local shadow")
        incoming = intent
        setContent {
            val first by rememberSaveable { mutableStateOf(intent.action) }
            if (LocalContext.current != this) error("context")
            if (LocalActivity.current != this) error("activity")
            if (requireNotNull(androidx.activity.compose.LocalActivity.current) != this) error("qualified")
            // The effect changes state while its own frame is still being built.
            LaunchedEffect(incoming) {
                if (incoming?.action == "awake") incoming = Intent("shown")
            }
            BackHandler(enabled = incoming?.action == "show") { incoming = intent }
            if (incoming?.action == "search") {
                BackHandler { incoming = Intent("show") }
            }
            first + ":" + incoming?.action
        }
    }
}
