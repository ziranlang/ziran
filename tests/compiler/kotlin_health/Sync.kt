package xyz.waozi.sleep

import android.app.Application
import androidx.health.connect.client.HealthConnectClient
import kotlinx.coroutines.*

class Probe : Application()
data class Night(val start: Long, val end: Long)
fun now() = 2600000000L

class Store {
    suspend fun records() = listOf(Night(2000000000L, 2100000000L))
    suspend fun importNights(records: List<Night>): Int {
        println(records[0].start)
        return records.size
    }
}

fun main() {
    val client = HealthConnectClient.getOrCreate(Probe())
    val scope = CoroutineScope(SupervisorJob() + Dispatchers.Unconfined)
    scope.launch { println(syncHealth(client, Store(), false)) }
}
