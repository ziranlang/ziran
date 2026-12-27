"""Run the real sleep-log search and tag extensions in both source orders."""
import argparse
from pathlib import Path
import re
import tempfile

from kotlin_package import check
from kotlin_sleep import declaration, run_jvm

TRACE = '''
fun Night.shadow(note: String): String = "$note/$tags/${this.note}"
fun main() {
    val night = Night(1L, 1704110400000L, note = "Early Morning", tags = "#tea #nap #tea")
    for (query in listOf("", " Morning ", "EARLY tea", "nap  early", "missing", "#nap 2024")) {
        println(night.matches(query))
    }
    println(night.tagSet().joinToString("/"))
    println(night.shadow("local"))
    println(Night(1L).tagSet().size)
    for (text in listOf("", "a", "b c", "\\t", "\\u00a0", "\\u0085", "\\ufeff")) {
        println(text.isNotBlank())
        println(text.any { it.isWhitespace() || it.isISOControl() })
    }
}
'''


def main(app):
    directory = app / 'src/main/java/xyz/waozi/sleep'
    model = (directory / 'Model.kt').read_text()
    lines = model.splitlines()
    diary = (directory / 'DiaryTools.kt').read_text().splitlines()
    start = model.index('data class Night(')
    night = model[start:model.index('\n}', start) + 2]
    night = re.sub(r'@PrimaryKey |@ColumnInfo\([^)]*\) ', '', night)
    package = declaration(lines, 'package ')
    with tempfile.TemporaryDirectory() as tmp, tempfile.TemporaryFile() as output:
        scratch = Path(tmp)
        source, definitions = scratch / 'Search.kt', scratch / 'Model.kt'
        definitions.write_text('\n'.join([package, declaration(lines, 'import java.time.*'),
                                         declaration(lines, 'fun day('), declaration(lines, 'fun now('), night]))
        source.write_text('\n'.join([package, declaration(diary, 'internal fun Night.matches('),
                                    declaration(diary, 'internal fun Night.tagSet('), TRACE]))
        run_jvm(source, scratch, output, definitions)
        output.seek(0)
        check([source, definitions], expected=output.read().decode())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    main(parser.parse_args().sleep.resolve())
