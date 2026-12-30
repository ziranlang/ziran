#!/usr/bin/env python3
"""A view with as many elements as fit is drawn and answers a click. One more is
an error that names the limit: 8,192 on the web, 65,536 in a native window."""

import os
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PROGRAM = '''import { signal } from "ziran";
const more = signal(false);
// <main>, <button> and its rows of 400 with 401 elements each.
const COUNT = LIMIT - 2;
const rows = Array.from({ length: Math.ceil(COUNT / 401) }, (_, i) =>
  Math.min(401, COUNT - i * 401)
);
export default (
  <window title="limit" w={400} h={200}>
    <main>
      <button
        id="more"
        onClick={() => {
          console.log("clicked");
          more.value = EXTRA;
        }}
      />
      {rows.map((count, row) => (
        <p>
          {Array.from({ length: count - 1 + (more.value && row === 0 ? 1 : 0) }, () => (
            <i />
          ))}
        </p>
      ))}
    </main>
  </window>
);
'''


def build(work, name, limit, extra, *options, later='export default ('):
    source = work / f'{name}.tsx'
    source.write_text(PROGRAM.replace('LIMIT', str(limit)).replace('EXTRA', extra)
                      .replace('export default (', later))
    output = work / name / 'index'
    subprocess.run([ROOT / 'build/ziran-compile', 'build', source, '-o', output, *options],
                   check=True, stdout=subprocess.DEVNULL, timeout=600,
                   env={**os.environ, 'ZIRAN_ROOT': str(ROOT)})
    return output


def main():
    chromium = os.environ.get('CHROMIUM') or shutil.which('chromium')
    with tempfile.TemporaryDirectory() as scratch:
        work = Path(scratch)
        for name, limit, extra, error in (
                ('full', 8192, 'false', ''),
                ('over', 8192, 'true', 'the view is full with 8192 elements; the rest are left out')):
            output = build(work, name, limit, extra, '--target', 'web')
            subprocess.run(['node', ROOT / 'tests/zx-image/view_limit.mjs', output.parent, error],
                           check=True, timeout=120, env={**os.environ, 'CHROMIUM': chromium})
        # The window adds the last element by itself, two seconds after it opened.
        later = ('setTimeout(() => {\n  console.log("adding");\n  more.value = true;\n}, 2000);\n'
                 'export default (')
        output = build(work, 'native', 65536, 'true', '--target', 'native', later=later)
        environment = {k: v for k, v in os.environ.items()
                       if k not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
        environment["HARMONY_DESKTOP_RECOVERY"] = "0"
        done = subprocess.run([ROOT / 'tools/private-display', 'timeout', '60', output],
                              capture_output=True, text=True, env=environment)
        assert 'adding' in done.stdout, done
        assert 'the view is full with 65536 elements; the rest are left out' in done.stderr, done
    print('PASS view limit: 8,192 elements on the web, 65,536 in a native window')


if __name__ == '__main__':
    main()
