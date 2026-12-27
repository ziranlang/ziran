package probe
import androidx.compose.runtime.*

data class Monitor(val id: Int)

@Composable
fun monitors(page: Int, event: ((Int) -> Unit) -> Unit): String {
    val readings = remember(page) { mutableStateMapOf(Monitor(3) to 61) }
    check(readings.getValue(Monitor(3)) == 61)
    val devices = remember(page) { mutableStateMapOf<String, String?>() }
    event { action ->
        when (action) {
            1 -> devices["B"] = "Band"
            2 -> devices["A"] = null
            3 -> {
                val keep = listOf("B")
                for (removed in devices.keys - keep.toSet()) devices.remove(removed)
            }
            4 -> devices.clear()
            5 -> devices.getOrPut("B") { "Other" }
        }
    }
    val snapshot = devices.toMap()
    return "${devices.size}/${devices["B"]}/${snapshot.containsKey("A")}/${devices.toSortedMap().keys.joinToString()}"
}
