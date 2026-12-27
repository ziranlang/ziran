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
    halves(listOf(Reading("sample", -7)))
}
