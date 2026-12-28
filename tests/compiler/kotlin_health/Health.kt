package probe

import android.app.Application
import androidx.health.connect.client.HealthConnectClient
import androidx.health.connect.client.permission.HealthPermission
import androidx.health.connect.client.records.HeartRateRecord
import androidx.health.connect.client.records.SleepSessionRecord
import androidx.health.connect.client.records.metadata.Metadata
import androidx.health.connect.client.request.ReadRecordsRequest
import androidx.health.connect.client.request.ChangesTokenRequest
import androidx.health.connect.client.time.TimeRangeFilter
import java.time.Instant
import java.time.ZoneId
import kotlinx.coroutines.*

class Probe : Application()

fun main() {
    val context = Probe()
    println(HealthConnectClient.getSdkStatus(context))
    val client = HealthConnectClient.getOrCreate(context)
    val scope = CoroutineScope(SupervisorJob() + Dispatchers.Unconfined)
    val waiting = scope.launch { client.getChanges("wait") }
    waiting.cancel()
    scope.launch { probe(client) }
}

private suspend fun probe(client: HealthConnectClient) {
    println(9.coerceIn(listOf(1, 2, 3).indices))
    println(listOf(1, 2, 3).chunked(2).size)
    val permission = HealthPermission.getReadPermission(SleepSessionRecord::class)
    println(client.permissionController.getGrantedPermissions().containsAll(setOf(permission)))
    val start = Instant.ofEpochMilli(1000L)
    val end = Instant.ofEpochMilli(9000L)
    val range = TimeRangeFilter.between(start, end)
    var page: String? = null
    do {
        val response = client.readRecords(ReadRecordsRequest(recordType = SleepSessionRecord::class,
            timeRangeFilter = range, pageToken = page))
        for (record in response.records) {
            println(record.metadata.dataOrigin.packageName)
            for (stage in record.stages) println(stage.startTime.toEpochMilli())
        }
        page = response.pageToken
    } while (page != null)
    val heart = client.readRecords(ReadRecordsRequest(HeartRateRecord::class, range))
    for (record in heart.records) for (sample in record.samples) println(sample.beatsPerMinute)
    val zone = ZoneId.systemDefault()
    val result = client.insertRecords(listOf(SleepSessionRecord(startTime = start,
        startZoneOffset = zone.rules.getOffset(start), endTime = end, endZoneOffset = zone.rules.getOffset(end),
        metadata = Metadata.unknownRecordingMethod(clientRecordId = "sleep-1000"))))
    println(result.recordIdsList[0])
    val token = client.getChangesToken(ChangesTokenRequest(setOf(SleepSessionRecord::class)))
    println(client.getChanges(token).nextChangesToken)
    try {
        client.deleteRecords(SleepSessionRecord::class, range)
    } catch (_: SecurityException) { println("denied") }
}
