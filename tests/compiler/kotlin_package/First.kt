package sdk.example

class First : Parent(7)

fun main() {
    val first: Any = First()
    val second: Any = Second()
    println(first is First)
    println(first is Second)
    println(second is Parent)
    println(First().value + Second().value)
}
