"""Assert providers follow actual cartridge references, using image metadata."""
import hashlib
import json
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    rows = []
    for name, audio, saves in [('wasm4-silent.zx', False, False),
                                ('star-drift.zx', True, False),
                                ('star-drift-python.zx', True, False),
                                ('wasm4-providers.zx', True, True),
                                ('wasm4-providers-c.zx', True, True)]:
        image = ROOT / 'build' / name
        inv = json.loads(subprocess.check_output([ROOT / 'build/ziran-compile', 'inspect', image, '--details']))
        services = inv['services']
        modules = [m['id'] for m in inv['modules']]
        natives = [n for m in inv['modules'] for n in m.get('nativeBindings', [])]
        assert ('audio' in services) == audio, (name, services)
        assert ('files.workspace' in natives) == saves, (name, natives)
        assert any('files/workspace-client.c' in m for m in modules) == saves, (name, modules)
        assert not any('/javascript/json.c' in m or '/lua/' in m or '/love/' in m or m.endswith('.ts') for m in modules), (name, modules)
        limit = 48 if saves else 32 if audio else 20
        assert image.stat().st_size <= limit * 1024, (name, image.stat().st_size)
        assert not inv['resources'], name
        rows.append(dict(image=name, bytes=image.stat().st_size,
                         sha256=hashlib.sha256(image.read_bytes()).hexdigest(),
                         modules=modules, nativeBindings=natives, services=services))
        print(name, image.stat().st_size, 'bytes; audio', audio, 'saves', saves)
    (ROOT / 'tests/benchmarks/wasm4/after-pruning.json').write_text(json.dumps(rows, indent=2) + '\n')


if __name__ == '__main__':
    main()
