package probe

import android.content.Context
import android.content.Intent
import android.content.pm.ShortcutInfo
import android.content.pm.ShortcutManager
import android.graphics.drawable.Icon as AndroidIcon
import android.os.Bundle
import android.provider.AlarmClock
import androidx.activity.ComponentActivity
import androidx.activity.enableEdgeToEdge
import androidx.activity.compose.setContent
import androidx.compose.runtime.DisposableEffect
import androidx.compose.ui.platform.LocalContext

private fun Context.publishShortcuts(): Boolean {
    val manager = getSystemService(ShortcutManager::class.java) ?: return false
    val actions = listOf(AlarmClock.ACTION_SET_ALARM to "New alarm", AlarmClock.ACTION_SHOW_ALARMS to "Alarms",
        "xyz.waozi.sleep.OPEN_DIARY" to "Sleep log", "xyz.waozi.sleep.OPEN_RELAX" to "Sleep sounds")
        .take(manager.maxShortcutCountPerActivity)
    if (manager.dynamicShortcuts.sortedBy { it.rank }.map { it.id to it.shortLabel.toString() } == actions) return false
    return manager.setDynamicShortcuts(actions.mapIndexed { rank, (action, label) ->
        ShortcutInfo.Builder(this, action).setShortLabel(label).setRank(rank)
            .setIcon(AndroidIcon.createWithResource(this, android.R.drawable.ic_media_play))
            .setIntent(Intent(this, Launch::class.java).setAction(action)).build()
    })
}

class Launch : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge(
            statusBarStyle = androidx.activity.SystemBarStyle.dark(android.graphics.Color.TRANSPARENT),
            navigationBarStyle = androidx.activity.SystemBarStyle.dark(0xff11182d.toInt()),
        )
        require(applicationContext.publishShortcuts())
        require(!applicationContext.publishShortcuts())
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
