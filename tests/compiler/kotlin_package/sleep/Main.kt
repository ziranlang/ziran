package xyz.waozi.sleep

fun main() {
    println(SettingSection.HEART.matches("Devices pulse"))
    println(soundPresets[1].first)
    println(soundPresets[1].second.audible)
    println(NatureMix(0f, 0f, 0f).audible)
    println(mixRate)
    println(breathAt(4000).seconds)
}
