package org.ziranlang.receiverprobe

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch

class AlarmReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        val app = context.applicationContext as ProbeApp
        val marker = intent.getStringExtra("marker") ?: error("Missing marker")
        require(marker.isNotEmpty())
        require(intent.getIntExtra("id", 0) == 9)
        require(intent.getLongExtra("at", 0L) == 1777000555000L)
        if (intent.action == "FIRE") {
            check(app.marker == "")
            app.marker = marker
            println("$marker cold FIRE")
            return
        }
        check(app.marker == marker)
        when (intent.action) {
            "CHECK" -> {
                val pending = goAsync()
                app.scope.launch {
                    delay(600)
                    println("$marker warm CHECK")
                    pending.finish()
                }
            }
            "PAIR" -> {
                val pending = goAsync()
                app.scope.launch {
                    println("$marker Alarm start")
                    delay(400)
                    println("$marker Alarm done")
                    pending.finish()
                }
            }
            "EXPIRE" -> {
                goAsync()
                println("$marker expired")
            }
            "RECOVER" -> println("$marker recovered")
            else -> error("Unexpected alarm action")
        }
    }
}
