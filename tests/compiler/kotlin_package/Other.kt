package sdk.example

internal const val baseValue = 14
internal data class Item(val value: Int)

private fun offset() = 3
internal fun doubleValue(item: Item) = item.value * 2
internal fun total(item: Item) = doubleValue(item) + offset()
