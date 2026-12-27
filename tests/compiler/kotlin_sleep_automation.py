"""Run Sleep's unmodified automation policy without starting either transport."""
import argparse
from pathlib import Path
import tempfile

from kotlin_package import check
from kotlin_sleep import run_jvm

TRACE = r'''package xyz.waozi.sleep
fun main() {
    val web = AutomationChannel.WEBHOOK
    val app = AutomationChannel.BROADCAST
    val url = "https://example.org:8443/sleep?token=a%2Fb"
    val target = "org.example.receiver_2"
    for (s in listOf(url, "https://[::1]/events", "", "http://example.org", "https:example.org",
        "https:///x", "https://name:secret@example.org", "https://example.org#private",
        "https://example.org:0", "https://example.org:65536", "https://example.org:",
        "https://bad host", "https://example.org\nheader", "https://example.org\\@elsewhere.org",
        "file:///data", "content://xyz")) println(web.accepts(s))
    for (s in listOf(target, "", "*", "org.*", "org.example/.Activity", "app", "org..example",
        "org.2bad", "org.example ", "org.example,org.second", "org.example\n", url)) println(app.accepts(s))
    val targets = AutomationChannel.entries.associateWith { if (it == web) url else target }
    for (channel in AutomationChannel.entries) {
        val blank = AutomationRule(channel)
        val saved = blank.replaceTarget(targets.getValue(channel))
        for (event in AutomationEvent.entries) {
            println(blank.allows(event))
            println(saved.allows(event))
            val selected: AutomationRule = saved.select(event, true)
            println(selected.allows(event))
            val active = selected.copy(enabled = true)
            for (other in AutomationEvent.entries) println(active.allows(other))
            println(active.select(event, true).events.size)
            println(active.select(event, false).enabled)
            println(active.replaceTarget("").allows(event))
        }
    }
    val start = AutomationEvent.SLEEP_TRACKING_STARTED
    val stop = AutomationEvent.SLEEP_TRACKING_STOPPED
    val both = AutomationRule(web, url, setOf(start, stop), true)
    println(both.replaceTarget("https://example.org/other").allows(start))
    println(both.replaceTarget(url).allows(start))
    println(both.select(start, false).allows(stop))
    println(both.select(start, false).allows(start))
    println(AutomationMessage(null, 9876543210000L).json())
    println(AutomationMessage(start, 1L).json())
}
'''


def main(app):
    rules = app / 'src/main/java/xyz/waozi/sleep/AutomationRules.kt'
    with tempfile.TemporaryDirectory() as tmp, tempfile.TemporaryFile() as output:
        scratch = Path(tmp)
        source = scratch / 'Policy.kt'
        source.write_text(TRACE)
        run_jvm(source, scratch, output, rules)
        output.seek(0)
        expected = output.read().decode()
        check([source, rules], expected=expected)
        print(f'{len(expected.splitlines())} automation outputs matched Kotlin/JVM')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    main(parser.parse_args().sleep.resolve())
