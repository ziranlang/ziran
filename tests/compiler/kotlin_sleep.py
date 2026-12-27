"""Run selected production declarations from Sleep on the existing ZX toolchain.

From the SDK root run python3 tests/compiler/kotlin_sleep.py ../../kryon/sleep
Append case names to isolate failures. No Android dependencies or compiler build.
Use --jvm to verify the expected values with the Kotlin 2.3.20 Gradle cache.
The JVM reference run is separate from the ZX result.
"""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
# File, declaration anchors, calls and exact Kotlin println results. Keep each
# dependency closure independent so one parser error cannot mask another.
CASES = {
    "stale_limit": ("Heart", ["internal const val HEART_STALE_MS ="], [
        ("HEART_STALE_MS", "30000"), ("29999L < HEART_STALE_MS", "true"),
    ]),
    "duration": ("Model", ["fun duration("], [
        ("duration(125)", "2h 5m"), ("duration(59)", "0h 59m"),
    ]),
    "brightness": ("Hue", ["internal fun hueBrightness("], [
        ("hueBrightness(-1)", "3"), ("hueBrightness(0)", "3"),
        ("hueBrightness(1)", "3"), ("hueBrightness(2)", "5"),
        ("hueBrightness(50)", "127"), ("hueBrightness(99)", "251"),
        ("hueBrightness(100)", "254"), ("hueBrightness(110)", "254"),
    ]),
    "transition": ("Hue", ["internal fun hueTransition("], [
        ("hueTransition(-100)", "0"), ("hueTransition(-1)", "0"),
        ("hueTransition(99)", "0"), ("hueTransition(100)", "1"),
        ("hueTransition(199)", "1"), ("hueTransition(20 * 60000L)", "12000"),
        ("hueTransition(6553399)", "65533"), ("hueTransition(6553400)", "65534"),
        ("hueTransition(6553500)", "65534"), ("hueTransition(7000000)", "65534"),
    ]),
    "fade": ("NatureMix", ["internal fun fadeGain("], [
        ("fadeGain(-10, 2) == 0f", "true"), ("fadeGain(1000, 2)", "0.5"),
        ("fadeGain(3000, 2) == 1f", "true"),
    ]),
    "breath": ("NatureMix", ["internal data class Breath(", "internal fun breathAt("], [
        ("breathAt(2000).expansion", "0.5"), ("breathAt(3999).seconds", "1"),
        ("breathAt(4000).inhale", "false"), ("breathAt(4000).seconds", "6"),
        ("breathAt(7000).expansion", "0.5"), ("breathAt(10000).seconds", "4"),
    ]),
    "pairing": ("ChallengeRules", ["internal val scanChallenges =", "internal fun needsPairing("], [
        ('needsPairing("QR")', "true"), ('needsPairing("NFC:")', "true"),
        ('needsPairing("QR:key:part")', "false"), ('needsPairing("Barcode:")', "true"),
        ('needsPairing("Barcode:42")', "false"), ('needsPairing("Math")', "false"),
    ]),
    "dream": ("Dreams", ["internal fun validDream("], [
        ('validDream("ñéüß汉字١٢٣٤")', "true"), ('validDream("012345678!")', "false"),
        ('validDream("abc123456!")', "false"), ('validDream("abc1234567")', "true"),
        ('validDream("123456789²Ⅷ")', "false"), ('validDream("123456789𐐀")', "false"),
        ('validDream("123456789\\u0301")', "false"), ('validDream("123456789九")', "true"),
        ('validDream("' + 'a' * 3998 + '🌙")', "true"),
        ('validDream("' + 'a' * 3999 + '🌙")', "false"),
    ]),
    "battery": ("Heart", ["internal fun monitorBattery("], [
        ("monitorBattery(byteArrayOf())", "null"),
        ("monitorBattery(byteArrayOf(-1))", "null"),
        ("monitorBattery(byteArrayOf(0))", "0"),
        ("monitorBattery(byteArrayOf(100))", "100"),
        ("monitorBattery(byteArrayOf(101))", "null"),
        ("monitorBattery(byteArrayOf(1, 2))", "null"),
    ]),
    "freshness": ("Heart", ["internal const val HEART_STALE_MS =", "internal data class MonitorStatus("], [
        ('MonitorStatus("ok").fresh(0)', "false"),
        ('MonitorStatus("ok", 1).fresh(0)', "false"),
        ('MonitorStatus("ok", 1).label(1)', "ok"),
        ('MonitorStatus("ok", 1).label(30001)', "No recent heart rate. Check sensor contact."),
        ('MonitorStatus("ok", 1).fresh(30000)', "true"),
        ('MonitorStatus("ok", 1).fresh(30001)', "false"),
    ]),
    "heart_rows": ("Heart", ["internal data class HeartMeasurement("], [
        ('HeartMeasurement(70, emptyList()).row(0L, true)', "0,70"),
        ('HeartMeasurement(66, emptyList()).row(23200L, true, true)', "23200,66,resume"),
        ('HeartMeasurement(61, listOf(992)).row(0L, true)', "0,61,start,1,992"),
        ('HeartMeasurement(62, listOf(960, 1024)).row(900L, false)', "900,62,rr,2,960,1024"),
    ]),
    "heart_packets": ("Heart", ["internal data class HeartMeasurement(",
                                "internal fun heartMeasurement(", "internal fun heartRate("], [
        ('heartRate(byteArrayOf())', "null"), ('heartRate(byteArrayOf(4, 60))', "null"),
        ('heartRate(byteArrayOf(0, -76))', "180"), ('heartRate(byteArrayOf(1, 4, 1))', "260"),
        ('heartRate(byteArrayOf(1, 45, 1))', "null"), ('heartRate(byteArrayOf(16, 60, 0))', "null"),
        ('heartMeasurement(byteArrayOf(31, 4, 1, 52, 18, 0, 4, -64, 3, 64, 4))?.row(0L, true)',
         "0,260,start,3,1024,960,1088"),
    ]),
    "heart_segments": ("Heart", ["internal data class HeartPoint(",
                                 "internal const val HEART_STALE_MS =", "internal data class HeartNight("], [
        ('HeartNight(listOf(HeartPoint(0, 61)), null).startsSegment(0)', "true"),
        ('HeartNight(listOf(HeartPoint(0, 61), HeartPoint(29999, 62)), null).startsSegment(1)', "false"),
        ('HeartNight(listOf(HeartPoint(0, 61), HeartPoint(30000, 62)), null).startsSegment(1)', "true"),
        ('HeartNight(listOf(HeartPoint(0, 61), HeartPoint(900, 62)), null, setOf(1)).startsSegment(1)', "true"),
    ]),
    "log_tags": ("DiaryTools", ["internal fun normalizeTags("], [
        ('normalizeTags("#Coffee,   coffee #Travel").joinToString(" ")', "#coffee #travel"),
        ('normalizeTags(" , # ").size', "0"),
    ]),
    "events": ("AutomationRules", ["enum class AutomationEvent("], [
        ("AutomationEvent.ALARM_ALERT_START.label", "Alarm ringing"),
        ("AutomationEvent.LULLABY_STOP.ordinal", "12"),
    ]),
    "settings": ("SettingSection", ["internal enum class SettingSection("], [
        ('SettingSection.HEART.matches("Devices pulse")', "true"),
        ('SettingSection.HEART.matches("devices sunrise")', "false"),
        ('SettingSection.entries.all { it.matches("  ") }', "true"),
        ('SettingSection.entries.filter { it.matches("light HUE") }.map { it.name }.joinToString()', "HUE"),
        *((f'SettingSection.entries.filter {{ it.matches("{query}") }}.map {{ it.name }}.joinToString()',
           "FILES, BACKUPS") for query in ("diary restore", "Sleep log backup", "sleep log backups")),
        ('SettingSection.AUTO.matches("automatic lights")', "false"),
    ]),
    "sound_presets": ("SettingSection", ["internal val soundPresets ="], [
        ('soundPresets.map { it.first }.joinToString()', "Drizzle, Coast, Storm"),
        ('soundPresets.all { it.second.audible }', "true"),
        ('NatureMix(0f, 0f, 0f).audible', "false"),
        ('soundPresets[0].second.rain == .55f', "true"),
        ('soundPresets[1].second.surf == .8f', "true"),
        ('soundPresets[2].second.wind == .65f', "true"),
    ]),
}


def declaration(lines, anchor):
    # Selected declarations have indented continuations and column-zero braces.
    starts = [i for i, line in enumerate(lines) if line.startswith(anchor)]
    if len(starts) != 1:
        raise ValueError(f"expected one declaration starting with {anchor!r}")
    start = starts[0]
    end = start + 1
    if lines[start].endswith("{"):
        end = lines.index("}", end) + 1
    else:
        while end < len(lines) and lines[end].startswith((" ", "\t")):
            end += 1
    return "\n".join(lines[start:end])


def declarations(directory, name):
    stem, anchors, _ = CASES[name]
    lines = (directory / f"{stem}.kt").read_text().splitlines()
    if "package xyz.waozi.sleep" not in lines:
        raise ValueError(f"unexpected package in {stem}.kt")
    body = [declaration(lines, anchor) for anchor in anchors]
    if name == "sound_presets":
        mix = (directory / "NatureMix.kt").read_text().splitlines()
        body.insert(0, declaration(mix, "internal data class NatureMix("))
    return body


def run_jvm(source, scratch, output, *dependencies, coroutines=False):
    cache = Path(os.environ.get("GRADLE_USER_HOME", Path.home() / ".gradle")) / "caches/modules-2/files-2.1"

    def jar(name, version="2.3.20", group="org.jetbrains.kotlin"):
        paths = list((cache / group / name / version).glob(f"*/{name}-{version}.jar"))
        if len(paths) != 1:
            raise ValueError(f"Expected one {name}-{version}.jar under {cache}")
        return str(paths[0])

    stdlib = jar("kotlin-stdlib")
    compiler = os.pathsep.join([stdlib, jar("kotlin-compiler-embeddable"), jar("kotlin-script-runtime"),
                                jar("kotlin-reflect", "2.2.10"), jar("annotations", "13.0", "org.jetbrains"),
                                jar("kotlinx-coroutines-core-jvm", "1.8.0", "org.jetbrains.kotlinx")])
    runtime = [stdlib]
    if coroutines:
        runtime.append(jar("kotlinx-coroutines-core-jvm", "1.10.2", "org.jetbrains.kotlinx"))
    java = ["java", "-XX:ActiveProcessorCount=1", "-Xmx384m", "-Dfile.encoding=UTF-8", "-cp"]
    subprocess.run([*java, compiler, "org.jetbrains.kotlin.cli.jvm.K2JVMCompiler", "-no-stdlib", "-no-reflect",
                    "-classpath", os.pathsep.join(runtime), "-jvm-target", "17", "-d", scratch, source, *dependencies], check=True, timeout=120)
    subprocess.run([*java, os.pathsep.join([str(scratch), *runtime]),
                    f"xyz.waozi.sleep.{source.stem}Kt"], stdout=output, check=True, timeout=60)


def verify_jvm(directory, scratch, cases):
    # One compilation, preserving the real package and shared declarations exactly once.
    body = dict.fromkeys(item for name in cases for item in declarations(directory, name))
    checks = [(name, expr, value) for name in cases for expr, value in CASES[name][2]]
    source = scratch / "SleepReference.kt"
    source.write_text("\n".join(["package xyz.waozi.sleep", *body, "fun main() {",
                                  *(f"    println({expr})" for _, expr, _ in checks), "}", ""]))
    reference = scratch / "reference.txt"
    with reference.open("wb") as out:
        run_jvm(source, scratch, out)
    output = reference.read_text()
    for (name, expr, expected), actual in zip(checks, output.splitlines(), strict=True):
        if actual != expected:
            raise ValueError(f"{name}: {expr} produced {actual!r}, expected {expected!r}")
    print(f"Kotlin/JVM matched {len(checks)} expressions across {len(cases)} cases")


def check(directory, scratch, name):
    checks = CASES[name][2]
    body = ["package xyz.waozi.sleep", *declarations(directory, name)]
    calls = [f"    println({expr})" for expr, _ in checks]
    source = scratch / f"{name}.kt"
    image = source.with_suffix(".zx")
    source.write_text("\n".join([*body, "fun main() {", *calls, "}", ""]))
    expected = "".join(value + "\n" for _, value in checks)
    for stage, command in [
        ("compile", [ROOT / "build/ziran-compile", "source", source, "-o", image]),
        ("run", [ROOT / "build/ziran-run", image]),
    ]:
        result = subprocess.run(command, cwd=ROOT, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)),
                                capture_output=True, text=True)
        if result.returncode:
            print(f"FAIL {name} {stage} ({result.returncode})", (result.stderr + result.stdout).strip())
            return False
        if stage == "run" and result.stdout != expected:
            print(f"FAIL {name} expected {expected!r}, got {result.stdout!r}")
            return False
    print(f"PASS {name}")
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--jvm", action="store_true", help="check expected outputs against Kotlin/JVM only")
    parser.add_argument("sleep", type=Path)
    parser.add_argument("cases", nargs="*", help=", ".join(CASES))
    args = parser.parse_args()
    cases = args.cases or list(CASES)
    if set(cases) - CASES.keys():
        parser.error("unknown case")
    directory = args.sleep / "src/main/java/xyz/waozi/sleep"
    with tempfile.TemporaryDirectory() as scratch:
        if args.jvm:
            verify_jvm(directory, Path(scratch), cases)
            return 0
        passed = sum(check(directory, Path(scratch), name) for name in cases)
    print(f"{passed}/{len(cases)} passed")
    return int(passed != len(cases))


if __name__ == "__main__":
    raise SystemExit(main())
