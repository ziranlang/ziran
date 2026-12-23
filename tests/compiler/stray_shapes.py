#!/usr/bin/env python3
"""An SVG shape in an HTML element gives a warning with its place and shows nothing, as in
a browser; the page around it still appears. Needs Xvfb."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
APP = '''export default function App() {
  const label = <text x="2" y="12">inside</text>;
  requestAnimationFrame(() => { console.log("drawn"); });
  return <window title="Stray"><p>above</p><text>lost</text>
    <div style={{ display: "flex" }}><line /><span>beside</span></div>
    <svg width="40" height="20">{label}<g><text x="2" y="12">in</text></g></svg></window>;
}
'''
TEXT = 'warning: <%s> is an SVG shape and shows nothing outside <svg>'

with tempfile.TemporaryDirectory(prefix='stray-') as temp:
    source, program = Path(temp, 'app.tsx'), Path(temp, 'app')
    source.write_text(APP)
    built = subprocess.run([str(ROOT / 'build/ziran-compile'), 'build', str(source), '--target',
                            'native', '-o', str(program)], capture_output=True, text=True,
                           cwd=ROOT, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))
    assert built.returncode == 0, built.stderr
    warnings = [line.split('app.tsx:')[1] for line in built.stderr.splitlines() if 'SVG' in line]
    assert warnings == [f'4:44: {TEXT % "text"}', f'5:38: {TEXT % "line"}'], built.stderr
    env = {k: v for k, v in os.environ.items() if k not in ('DISPLAY', 'WAYLAND_DISPLAY')}
    shown = subprocess.run(['xvfb-run', '-a', 'timeout', '5', 'stdbuf', '-oL', str(program)],
                           capture_output=True, text=True, env=dict(env, XDG_DATA_HOME=temp))
    assert shown.returncode == 124 and 'drawn' in shown.stdout, (shown.returncode, shown.stderr)
    assert shown.stderr.count('shows nothing outside <svg>') == 1, shown.stderr
print('PASS stray SVG shapes give warnings and show nothing')
