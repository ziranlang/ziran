"""Compare Sleep's automation preference decoder against Kotlin/JVM, offline."""
import argparse
from pathlib import Path
import tempfile

from kotlin_package import check
from kotlin_sleep import run_jvm

TRACE = '''package xyz.waozi.sleep
private fun decode(channel: AutomationChannel, data: Map<String, Any?>): AutomationRule {
@DECODER@
}
fun main() {
    val channel = AutomationChannel.BROADCAST
    val target = "org.example.receiver"
    val events = AutomationEvent.entries
    val data = mutableMapOf<String, Any?>()
    for (selection in listOf(null, false, "ALARM_ALERT_START", listOf("ALARM_ALERT_START"),
            setOf("UNKNOWN"), setOf("SLEEP_TRACKING_STOPPED", "SLEEP_TRACKING_STARTED", "UNKNOWN"),
            events.map { it.name }.toSet())) {
        data["events"] = selection
        for (flag in listOf(null, false, true, "true")) {
            data["target"] = target
            data["enabled"] = flag
            val rule = decode(channel, data)
            println(rule.enabled)
            println(rule.target)
            println(rule.events.size)
            for (event in rule.events) println(event.name)
            for (event in events) println(rule.allows(event))
        }
    }
    val start = AutomationEvent.SLEEP_TRACKING_STARTED
    val stop = AutomationEvent.SLEEP_TRACKING_STOPPED
    val saved = AutomationRule(channel, target, setOf(stop, start), true)
    data["events"] = setOf(start.name, stop.name)
    data["enabled"] = true
    val restored = decode(channel, data)
    println(restored == saved)
    println(restored !== saved)
    println(restored.equals(saved))
    println(restored != saved.select(start, false))
    println(restored != saved.replaceTarget("org.example.other"))
    println(restored != saved.copy(enabled = false))
    println(restored != saved.copy(channel = AutomationChannel.WEBHOOK))
    println((restored to 1) == (saved to 1))
    println(setOf(restored, saved).size)
    println(saved in setOf(restored))
    println((setOf(restored) - saved).size)
    println(mapOf("rule" to restored) == mapOf("rule" to saved))
    println(mapOf("rule" to restored) != mapOf("other" to saved))
    println(mapOf("rule" to restored) != mapOf("rule" to saved.copy(enabled = false)))
    println(arrayOf(start, stop) != arrayOf(start, stop))
    println(setOf(start, stop) == setOf(stop, start))
    println(setOf(start) != setOf(stop))
    val destination = mutableSetOf(4, 4, 2)
    val source = listOf(1, 2, 3, 4, 3, 1)
    val selected = source.filterTo(destination) { it != 2 }
    println(selected === destination)
    println(selected.add(4))
    println(destination.add(5))
    println(selected.joinToString(","))
    val running = mutableSetOf<Int>()
    source.filterTo(running, { running.size < 2 })
    println(running.joinToString(","))
    val output = mutableListOf(4)
    println(source.filterTo(output) { it != 2 }.joinToString(","))
}
'''


def main(app):
    package = app / 'src/main/java/xyz/waozi/sleep'
    rules = package / 'AutomationRules.kt'
    code = (package / 'Automation.kt').read_text()
    start = code.index('        val events = ', code.index('internal fun read('))
    end = code.index('\n    }', start)
    with tempfile.TemporaryDirectory() as tmp, tempfile.TemporaryFile() as output:
        scratch = Path(tmp)
        source = scratch / 'Restore.kt'
        source.write_text(TRACE.replace('@DECODER@', code[start:end]))
        run_jvm(source, scratch, output, rules)
        output.seek(0)
        expected = output.read().decode()
        check([source, rules], expected=expected)
        print(f'{len(expected.splitlines())} restore outputs matched Kotlin/JVM')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    main(parser.parse_args().sleep.resolve())
