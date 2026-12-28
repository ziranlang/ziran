/* A Long keeps its type in an intent when it comes from a method or a conditional. */
import android.content.Intent

data class Wake(val on: Boolean, val snooze: Long = 0) {
    fun next(after: Long): Long {
        return after * 1000L
    }
}

fun show(intent: Intent) {
    println(intent.getLongExtra("due", 1L))
}
fun direct(wake: Wake, after: Long) {
    show(Intent("wake").putExtra("due", wake.next(after)))
}
fun chosen(wake: Wake, after: Long) {
    val due = if (wake.on && wake.snooze == 0L) wake.next(after) else 0L
    show(Intent("wake").putExtra("id", 1).putExtra("due", due))
}

fun main() {
    direct(Wake(true), 9000000000L)
    chosen(Wake(true), 9000000000L)
    chosen(Wake(false), 9000000000L)
}
