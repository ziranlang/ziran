package xyz.waozi.sleep

data class Night(val movement: String, val grade: Char = 'A')

fun append(night: Night, peak: Float) =
    night.movement + ('A' + (peak * 6).toInt().coerceIn(0, 25))

fun shift(c: Char, by: Int) = c + by

fun offset(): Int = 4

fun main() {
    val n = 3
    println('A' + 3)
    println("x" + ('A' + n))
    println(append(Night("AB"), 1.5f))
    var movement = ""
    for (peak in listOf(0f, 0.5f, 2f, 9f)) movement = append(Night(movement), peak)
    println(movement)
    println(movement.all { it in 'A'..'Z' })
    val c: Char = 'A' + n
    println("y" + c)
    println("${'A' + n}")
    println(shift('d', -3))
    println('A' + offset())
    println('a' + "bc")
    println('D' - 'A')
    println('D' - 1)
    println('\uffff' + 1 == '\u0000')
    val s = "ACZ"
    val i = 1
    println(s[i] - 'A')
    println("${s[i] - 'A'}/25")
    println(s[i] + 1)
    val last = s[2]
    println(last - 'A')
    println(last - 1)
    println(last - s[0])
    var step = 'a'
    step += 2
    println(step)
    step -= 1
    println(step)
    var next = ""
    for (letter in s) next += letter + 1
    println(next)
    println(s.map { it - 'A' })
    val night = Night("", 'C')
    println(night.grade + 1)
    println(night.movement + night.grade)
    println(('A' + 1) + 1)
    println("ab" + 'c' + 1)
    val quote = '\''
    println(quote + 1)
    println('é' - 'e')
    println(s.map { it + 1 })
    println(s.map { c -> c - 1 })
    println(s.count { it - 1 == 'B' })
    println(s.let { it + 1 })
    s.forEachIndexed { index, c -> println(c + index) }
    println(('a'..'c').map { it + 1 })
    for (c in 'a'..'c') println(c + 1)
}
