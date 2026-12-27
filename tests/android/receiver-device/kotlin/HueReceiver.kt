package org.ziranlang.receiverprobe

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch

class HueReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        val app = context.applicationContext as ProbeApp
        val marker = intent.getStringExtra("marker") ?: error("Missing marker")
        require(marker.isNotEmpty())
        require(intent.getIntExtra("id", 0) == 9)
        require(intent.getLongExtra("at", 0L) == 1777000555000L)
        check(app.marker == marker)
        when (intent.action) {
            null -> println("$marker warm Hue")
            "PAIR" -> {
                val pending = goAsync()
                app.scope.launch {
                    println("$marker Hue start")
                    delay(400)
                    println("$marker Hue done")
                    pending.finish()
                }
            }
            else -> error("Unexpected Hue action")
        }
    }
}
