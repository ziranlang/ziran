package sdk.example

private fun halves(rows: List<Reading>) {
    for ((_, amount) in rows) println(amount / 2)
    for (row in rows) println(row.amount / 2)
}

fun main() {
    println(primary.value)
    println(total(primary))
    println(doubled)
    println(amount() / 2)
    val descending = 3 downTo 2
    for (i in descending) println(i / 2)
    for (i in -3L..<-2L) println(i / 2)
    for (i in listOf(4, 7).indices) println(i / 2)
    halves(listOf(Reading("sample", -7)))
}
