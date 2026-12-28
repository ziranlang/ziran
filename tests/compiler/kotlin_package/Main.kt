package sdk.example

fun main() {
    val item = Item(baseValue)
    println(item.value)
    println(doubleValue(item))
    println(total(item))
    println(item.combine(3))
}
