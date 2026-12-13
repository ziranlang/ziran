"""Build the live Material gallery and its source index from the same TSX."""

import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parent.parent
EXAMPLES = ROOT / 'examples/material-gallery'
ASSETS = ROOT / 'site/assets'
OUTPUT = ASSETS / 'mui-runtime'
CATEGORIES = [
    'Inputs', 'Data display', 'Feedback', 'Surfaces', 'Navigation', 'Layout', 'Utilities',
]


def snippet(name, components, body):
    """Make a standalone entry with the public imports used in Ziran projects."""
    hooks = 'createRoot, useState' if 'useState(' in body else 'createRoot'
    return f'''import {{ {', '.join(components)} }} from "ziran/mui/material";
import {{ {hooks} }} from "ziran/react";
import "./preview.css";

{body}

const render = createRoot({name});
export default <main className="mui preview">{{render()}}</main>;
'''


def collect(staging):
    inventory = json.loads((ROOT / 'tests/coverage/mui/inventory.json').read_text())
    features = {item['id'] for item in inventory['features']}
    demos = {}
    used = set()
    imports = []
    # Each exported, zero-argument view is one copyable example. Only a
    # top-level closing brace ends the body in the formatted source files.
    view = re.compile(r'^export function (\w+)\(\) \{.*?^\}', re.M | re.S)
    for category in CATEGORIES:
        module = EXAMPLES / category.lower().replace(' ', '-')
        source = module.with_suffix('.tsx').read_text()
        names = []
        for match in view.finditer(source):
            name, body = match[1], match[0]
            components = sorted(set(re.findall(r'<([A-Z]\w*)\b', body)))
            if name in demos or not components:
                raise ValueError(f'Invalid gallery entry {name}')
            names.append(name)
            used.update(components)
            demos[name] = dict(category=category, components=components,
                               source=snippet(name, components, body))
        path = json.dumps(os.path.relpath(module, staging))
        imports.append(f'import {{ {", ".join(names)} }} from {path};')
    if used != features:
        raise ValueError(f'Material inventory and examples differ: {sorted(used ^ features)}')
    return demos, imports, len(used)


def build():
    with TemporaryDirectory(prefix='ziran-material-') as staging:
        demos, imports, count = collect(staging)
        # A single shared ZX image, one isolated document per visible example.
        # The gallery sets the document ID before the first render.
        entry = Path(staging) / 'gallery.tsx'
        entry.write_text('\n'.join(imports) + f'''
import {{ createRoot }} from "{os.path.relpath(ROOT / 'modules/react', staging)}";
import "{os.path.relpath(ASSETS / 'mui-preview.css', staging)}";
const views: Record<string, () => JSX.Element> = {{ {', '.join(demos)} }};
function Gallery(): JSX.Element {{
  const name = document.querySelector("html")!.id;
  return views[name]();
}}
const render = createRoot(Gallery);
export default <main className="mui preview">{{render()}}</main>;
''')
        subprocess.run(
            ['./ziran', 'build', entry, '--target', 'web', '-o', ROOT / 'build/mui-gallery'],
            cwd=ROOT, check=True,
        )

    OUTPUT.mkdir(exist_ok=True)
    image = (ROOT / 'build/mui-gallery-web.zx').read_bytes()
    image_id = hashlib.sha256(image).hexdigest()[:12]
    script = (ROOT / 'build/mui-gallery.js').read_text()
    script = script.replace('./mui-gallery-web.zx', f'./mui-gallery-web.zx?v={image_id}')
    script_id = hashlib.sha256(script.encode()).hexdigest()[:12]
    (OUTPUT / 'mui-gallery-web.zx').write_bytes(image)
    (OUTPUT / 'mui-gallery.js').write_text(script)
    index = dict(script=f'mui-gallery.js?v={script_id}', demos=demos)
    (OUTPUT / 'examples.json').write_text(json.dumps(index, ensure_ascii=False))
    print(f'Built {len(demos)} live examples covering {count} Material components')


if __name__ == '__main__':
    build()
