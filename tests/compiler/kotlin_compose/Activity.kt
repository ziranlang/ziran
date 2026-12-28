package probe

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import androidx.activity.ComponentActivity as Screen
import androidx.activity.compose.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.platform.LocalContext

val Context.app
    get() = applicationContext

fun Context.appOwner(): Context = app

data class Draft(val name: String?, val stamp: Long) : java.io.Serializable

enum class Channel { LIGHT, SOUND }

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
            // A new activity takes back the values of the old one, whatever their type.
            val draft by rememberSaveable { mutableStateOf<Draft?>(Draft(intent.action, 5000000000L)) }
            val order by rememberSaveable { mutableStateOf(listOf(3, intent.action!!.length)) }
            val source by rememberSaveable { mutableStateOf<Uri?>(Uri.parse("content://probe/" + intent.action)) }
            val channel by rememberSaveable { mutableStateOf(if (intent.action == "again") Channel.LIGHT else Channel.SOUND) }
            if (channel != (if (first == "again") Channel.LIGHT else Channel.SOUND)) error("saved constant")
            for (each in Channel.entries) key(each) {
                val note by rememberSaveable { mutableStateOf(each.name + intent.action) }
                if (note != each.name + first) error("saved group of " + each.name)
            }
            // A key without a saved form only starts its group afresh.
            key(this) {
                val note by rememberSaveable { mutableStateOf(intent.action) }
                if (note != intent.action) error("group of an unknown key")
            }
            if (draft != Draft(first, 5000000000L)) error("saved draft")
            if (order != listOf(3, first!!.length)) error("saved list")
            val chosen by rememberSaveable { mutableStateOf(setOf("b", intent.action!!)) }
            if (chosen != setOf(first!!, "b")) error("saved set")
            if (source.toString() != "content://probe/" + first) error("saved address")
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
