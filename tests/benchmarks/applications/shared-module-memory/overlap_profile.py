"""First-frame trace for a standalone pair, on a disposable private display."""
from contextlib import ExitStack
from pathlib import Path
import json
import os
import tempfile
import time
import sys
import subprocess

from baseline_pilot import fixture, close, opened, process, profile, server
from overlap import ROOT, compare


def capture(paths):
    with tempfile.TemporaryDirectory() as tmp, server() as (display, conn), ExitStack() as stack:
        traces = []
        apps = []
        for i, path in enumerate(paths):
            if path.name == 'workbook.zx.bin':
                # Embedded production guest is eager. Charge all linked guest bodies.
                traces.append('all')
                continue
            home = Path(tmp)/str(i)
            env = profile(home, display)
            (home/"namespace").mkdir()
            env["ZX_NAMESPACE_ROOT"] = str(home/"namespace")
            env.update(SQLITE_HOME=str(Path.home()/'.local/sqlite3'), ZIRAN_ROOT=str(ROOT),
                       BUILD_DIR=str(ROOT/'build'), XDG_CACHE_HOME=os.environ.get('XDG_CACHE_HOME', str(Path.home()/'.cache')))
            env['PKG_CONFIG_PATH'] = subprocess.check_output(
                ['sh', ROOT/'tools/native-env', '--print-pkg-config-path'], text=True).strip()
            traces.append(home/'entries.tsv')
            env['ZIRAN_MODULE_PROFILE'] = str(home/'modules.tsv')
            env['ZIRAN_EXECUTION_PROFILE'] = str(traces[-1])
            env['ZIRAN_HEAP_PROFILE'] = str(home/'heap.json')
            previous = {w.id for w in conn.screen().root.query_tree().children}
            command = [ROOT/'ziran', 'run', path]
            if path.name == 'workbook.zx':
                command.extend(['--', fixture(env,'A',17)])
            proc = stack.enter_context(process(command, cwd=ROOT, env=env))
            app = dict(proc=proc, start=time.monotonic())
            opened(conn, app, previous)
            apps.append(app)
        for app in apps:
            close(conn,app['window'],app['proc'])
        result = compare(paths, traces, ROOT/'build/overlap')
        for image, path in zip(result['images'], traces):
            if path == 'all':
                continue
            image['heap_profile'] = json.loads((path.parent/'heap.json').read_text())
            with (path.parent/'modules.tsv').open() as spans:
                for line in spans:
                    if line.startswith('# dropped='):
                        image['trace_status'] = line.strip()
        return result


if __name__ == '__main__':
    print(json.dumps(capture([Path(p).resolve() for p in sys.argv[1:]]), indent=2))
