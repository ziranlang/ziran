package xyz.waozi.sleep

private fun showSettings(settingsQuery: String) {
    println("[$settingsQuery]")
    val matches = SettingSection.entries.filter { it.matches(settingsQuery) }
    for ((group, sections) in matches.groupBy { it.group }) {
        println(group)
        for (section in sections) println(section.name)
    }
}

fun main() {
    showSettings("")
    showSettings("diary")
    showSettings("DEVICES pulse")
    showSettings("no matches")
    // Interleaved keys exercise order of first appearance and encounter order.
    val order = listOf(SettingSection.HUE, SettingSection.AUTO, SettingSection.HEART,
        SettingSection.GOAL, SettingSection.HEALTH, SettingSection.HUE)
    var calls = 0
    val grouped = order.groupBy { calls++; it.group }
    for ((group, sections) in grouped) {
        println(group)
        println(sections.map { it.name }.joinToString("|"))
    }
    println(calls)
    for ((name, preset) in soundPresets) println("$name/${preset.audible}")
    for ((_, value) in listOf(11 to 7, 12 to 8)) println(value)
}
