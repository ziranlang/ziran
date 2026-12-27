import okio.FileSystem
import okio.Path.Companion.toOkioPath
import androidx.datastore.preferences.core.*
import java.io.File
import androidx.datastore.core.okio.OkioStorage
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.runBlocking

fun main(args: Array<String>) = runBlocking<Unit> {
    val file = File(args[0])
    val store = PreferenceDataStoreFactory.create(
        storage = OkioStorage(FileSystem.SYSTEM, PreferencesSerializer) { file.toOkioPath() }
    )
    val goal = intPreferencesKey("minutes")
    val other = stringPreferencesKey("étoile 🌙")
    val large = longPreferencesKey("large")
    val names = stringSetPreferencesKey("names")
    val bytes = byteArrayPreferencesKey("bytes")
    val payload = ByteArray(65537) { it.toByte() }
    if (args[1] == "seed") {
        store.edit {
            it[goal] = Int.MIN_VALUE
            it[other] = "night"
            it[large] = Long.MAX_VALUE
            it[names] = setOf("one", "two")
            it[bytes] = payload
        }
    } else {
        val prefs = store.data.first()
        check(prefs[goal] == args[1].toInt())
        check(prefs[other] == "night" && prefs[large] == Long.MAX_VALUE)
        check(prefs[names] == setOf("one", "two"))
        check(prefs[bytes]!!.contentEquals(payload))
    }
}
