"""Compile lazy ZX libraries for the page engine.

web-library.py COMPILER OUTPUT.inc SCRIPT.js ... ADAPTER.c ...

A C adapter returns a record with one private entry named _<file stem>.

kit.js comes before the text of each other script, which ends with `return web({ names })`. A long
script names files with its first parts in lines `// parts: folder/file.js ...`. All of it is the body
of a function, because the scripts of a page share their top-level names. The result is
a C table with the names and the ZX image of every script, which src/ui/html/dom_library.h loads.
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

LAST = re.compile(r'\nreturn web\(\{(.+?)\n\}\);\s*$', re.S)
NAME = re.compile(r'^  (\w+)\b', re.M)
PARTS = re.compile(r'^// parts: (.+)$', re.M)


def main():
    compiler, output, *scripts = sys.argv[1:]
    images, rows = [], []
    with tempfile.TemporaryDirectory() as folder:
        scripts = [Path(script) for script in scripts]
        shared = next(script for script in scripts if script.name == 'kit.js').read_text()
        for script in scripts:
            image = Path(folder, 'library.zx')
            if script.suffix == '.c':
                source = script
                listed = '_' + script.stem
            else:
                if script.name == 'kit.js' or script.parent.name != 'library':
                    continue
                text = script.read_text()
                parts = [script.parent / part for line in PARTS.findall(text) for part in line.split()]
                text = ''.join(part.read_text() for part in parts) + text
                names = LAST.search(text)
                if not names:
                    raise SystemExit(f'{script}: expected a last line of the form return web({{ names }}), one name in a line')
                source = Path(folder, 'library.web.js')
                source.write_text('return ((TypeError) => {' + shared + text + '})(TypeError);\n')
                listed = ' '.join(NAME.findall(names[1]))
            subprocess.run([compiler, 'encode', source, '-o', image], check=True)
            name, data = script.stem.replace('-', '_'), image.read_bytes()
            lines = (','.join(map(str, data[i:i + 32])) for i in range(0, len(data), 32))
            images.append(f'static const unsigned char web_library_{name}[] = {{\n' + ',\n'.join(lines) + '};\n')
            rows.append(f'    {{"{listed}", web_library_{name}, sizeof web_library_{name}}}')
    Path(output).write_text('/* Made by tools/web-library.py. */\n' + ''.join(images)
                            + 'static const struct {\n  const char *names;\n  const unsigned char *image;\n'
                              '  size_t size;\n} web_libraries[] = {\n' + ',\n'.join(rows) + '};\n')


if __name__ == '__main__':
    main()
