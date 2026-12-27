package probe

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.runtime.DisposableEffect
import androidx.compose.ui.platform.LocalContext

class Launch : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val prefs = applicationContext.getSharedPreferences("activity_probe", MODE_PRIVATE)
        val alarm = intent.getLongExtra("alarm", -1L)
        setContent {
            val owner = LocalContext.current
            DisposableEffect(alarm) {
                require(owner == this@Launch)
                require(prefs.edit().putString("action", intent.action).putLong("alarm", alarm).commit())
                finish()
                onDispose { prefs.edit().putBoolean("disposed", true).apply() }
            }
        }
    }
}
