package xyz.waozi.sleep

import kotlin.math.roundToInt

fun calibrationCases() {
    val silence = Echo(0.0, 0.0, 0.0)
    val steady = Echo(100.0, 0.0, 0.0)
    val background = List(20) { silence }
    val baseline = List(sonarBaseline) { steady }
    val calibration = SonarCalibration(background, baseline)

    // Report thousandths so the comparison is independent of float formatting.
    println((calibration.movement(steady)!! * 1000).roundToInt())
    println((calibration.movement(Echo(110.0, 0.0, 0.0))!! * 1000).roundToInt())
    println((calibration.movement(Echo(0.0, 100.0, 0.0))!! * 1000).roundToInt())
    println(calibration.movement(silence))
    println(calibration.movement(steady))
    println((calibration.movement(steady)!! * 1000).roundToInt())

    repeat(49) { check(calibration.movement(silence) == null) }
    try {
        calibration.movement(silence)
    } catch (failure: SonarFailure) {
        println(failure.message)
    }
    try {
        SonarCalibration(background, List(sonarBaseline) { silence })
    } catch (failure: SonarFailure) {
        println(failure.message)
    }
    try {
        SonarCalibration(background, List(sonarBaseline) {
            if (it % 2 == 0) steady else Echo(150.0, 0.0, 0.0)
        })
    } catch (failure: SonarFailure) {
        println(failure.message)
    }
}
