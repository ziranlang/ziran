package sdk.example

private fun offset() = 7
internal val primary = Item(baseValue + offset())
internal fun amount() = 11
internal val doubled get() = doubleValue(primary)

internal data class Reading(val name: String, val amount: Int)
