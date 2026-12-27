"""Run selected production declarations from Sleep on the existing ZX toolchain.

From the SDK root run python3 tests/compiler/kotlin_sleep.py ../kryon/sleep
Append case names to isolate failures. No Android dependencies or compiler build.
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
        ("hueBrightness(0)", "3"), ("hueBrightness(50)", "127"),
        ("hueBrightness(101)", "254"),
    ]),
    "transition": ("Hue", ["internal fun hueTransition("], [
        ("hueTransition(-100)", "0"), ("hueTransition(199)", "1"),
        ("hueTransition(7000000)", "65534"),
    ]),
    "pairing": ("ChallengeRules", ["internal val scanChallenges =", "internal fun needsPairing("], [
        ('needsPairing("QR")', "true"), ('needsPairing("NFC:")', "true"),
        ('needsPairing("Barcode:42")', "false"), ('needsPairing("Math")', "false"),
    ]),
    "dream": ("Dreams", ["internal fun validDream("], [
        ('validDream("abc123456!")', "false"), ('validDream("abc1234567")', "true"),
    ]),
    "battery": ("Heart", ["internal fun monitorBattery("], [
        ("monitorBattery(byteArrayOf(100))", "100"),
        ("monitorBattery(byteArrayOf(101))", "null"),
        ("monitorBattery(byteArrayOf(1, 2))", "null"),
    ]),
    "freshness": ("Heart", ["internal const val HEART_STALE_MS =", "internal data class MonitorStatus("], [
        ('MonitorStatus("ok").fresh(0)', "false"),
        ('MonitorStatus("ok", 1).fresh(30000)', "true"),
        ('MonitorStatus("ok", 1).fresh(30001)', "false"),
    ]),
    "events": ("AutomationRules", ["enum class AutomationEvent("], [
        ("AutomationEvent.ALARM_ALERT_START.label", "Alarm ringing"),
        ("AutomationEvent.LULLABY_STOP.ordinal", "12"),
    ]),
    "settings": ("SettingSection", ["internal enum class SettingSection("], [
        ('SettingSection.HEART.matches("Devices pulse")', "true"),
        ('SettingSection.HEART.matches("devices sunrise")', "false"),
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


def check(directory, scratch, name):
    stem, anchors, checks = CASES[name]
    lines = (directory / f"{stem}.kt").read_text().splitlines()
    if "package xyz.waozi.sleep" not in lines:
        raise ValueError(f"unexpected package in {stem}.kt")
    body = ["package xyz.waozi.sleep", *(declaration(lines, anchor) for anchor in anchors)]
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
    parser.add_argument("sleep", type=Path)
    parser.add_argument("cases", nargs="*", help=", ".join(CASES))
    args = parser.parse_args()
    cases = args.cases or list(CASES)
    if set(cases) - CASES.keys():
        parser.error("unknown case")
    directory = args.sleep / "src/main/java/xyz/waozi/sleep"
    with tempfile.TemporaryDirectory() as scratch:
        passed = sum(check(directory, Path(scratch), name) for name in cases)
    print(f"{passed}/{len(cases)} passed")
    return int(passed != len(cases))


if __name__ == "__main__":
    raise SystemExit(main())
