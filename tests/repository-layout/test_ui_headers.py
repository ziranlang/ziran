"""Keep private UI state behind the SDK host, including through local headers."""
from pathlib import Path
import json
import re
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
from packages import manifest

PRIVATE = {'zx/ui/internal.h', 'bundle_internal.h', 'ui/select.h', 'ui/choice.h',
           'ui/range.h', 'ui/gauge.h', 'ui/dialog.h', 'ui/popover.h'}
# Preserve quoted strings such as "/*" while removing comments before directives.
TOKENS = re.compile(r'''("(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*')|//[^\n]*|/\*.*?\*/''', re.S)
INCLUDE = re.compile(r'^\s*#\s*include\s*(["<])([^">\n]+)[">]', re.M)


def private_paths(root, units):
    """Follow literal includes across all platform branches, stopping at the first private edge."""
    private = {root / 'src' / name for name in PRIVATE}
    links = {}

    def headers(source):
        text = source.read_text().replace('\\\n', '')
        text = TOKENS.sub(lambda match: match[1] or ' ', text)
        for quote, name in INCLUDE.findall(text):
            bases = [root / 'src', root / 'modules']
            if quote == '"':
                bases.insert(0, source.parent)
            for base in bases:
                path = base / name
                if path.is_file():
                    target = path.resolve()
                    if target.is_relative_to(root):
                        yield target
                    break

    for unit in units:
        seen = set()
        pending = [(unit,)]
        while pending:
            chain = pending.pop()
            source = chain[-1]
            if source in seen:
                continue
            seen.add(source)
            if source not in links:
                links[source] = list(headers(source))
            for target in links[source]:
                if target in private:
                    yield ' -> '.join(str(p.relative_to(root)) for p in (*chain, target))
                else:
                    pending.append((*chain, target))


def host_units():
    catalog = json.loads((ROOT / 'modules/catalog.json').read_text())
    for group in catalog.values():
        for name in group:
            folder = ROOT / 'modules' / name
            files, _ = manifest.collect_files(folder, manifest.load_package(folder))
            yield from (folder / file for file in files if file.endswith('.c'))


class ModuleHeaders(unittest.TestCase):
    def test_host_dependencies(self):
        # Retire each edge with its adapter. Three builds and hit-tests WebGL nodes.
        self.assertCountEqual(private_paths(ROOT, host_units()), [
            'modules/love/ui.c -> src/zx/ui/internal.h',
            'modules/love/ui_platform.c -> src/zx/ui/internal.h',
            'modules/three/web.c -> src/bundle_internal.h',
        ])

    def test_includes(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            for name in ('zx/ui/internal.h', 'zx/ui/builder.h', 'ui/select.h'):
                header = root / 'src' / name
                header.parent.mkdir(parents=True, exist_ok=True)
                header.touch()
            folder = root / 'modules/sample'
            folder.mkdir(parents=True)
            unit = folder / 'view.c'
            unit.write_text('#include "zx/ui/builder.h"\n/*\n#include "ui/select.h"\n*/\n')
            self.assertEqual(list(private_paths(root, [unit])), [])
            unit.write_text('const char *s = "/*";\n#include <zx/ui/internal.h>\n#include "local.h"\n// */\n')
            (folder / 'local.h').write_text('#include "local.h"\n#include "../../src/ui/select.h"\n')
            self.assertCountEqual(private_paths(root, [unit]), [
                'modules/sample/view.c -> src/zx/ui/internal.h',
                'modules/sample/view.c -> modules/sample/local.h -> src/ui/select.h',
            ])


if __name__ == '__main__':
    unittest.main()
