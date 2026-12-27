package org.ziranlang.receiverprobe

import android.app.Application
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob

class ProbeApp : Application() {
    val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    var marker = "uninitialized"

    override fun onCreate() {
        super.onCreate()
        check(marker == "uninitialized")
        marker = ""
    }
}

fun main() {
    error("Receiver probe should not invoke main")
}
