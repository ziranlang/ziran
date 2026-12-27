package xyz.waozi.sleep

private fun traceBytes(bytes: ByteArray) {
    println(bytes.size)
    for (byte in bytes) println(byte.toInt())
}

private fun trace(text: String) {
    traceBytes(text.toByteArray(Charsets.UTF_8))
}

fun main() {
    trace(AutomationMessage(null, 9876543210000L).json())
    trace(AutomationMessage(AutomationEvent.SLEEP_TRACKING_STARTED, 1L).json())
    trace("Aé眠🌙")
    traceBytes("Aé眠🌙".toByteArray())
    traceBytes("Aé眠🌙".toByteArray(charset = Charsets.UTF_8))
    trace("")
}
