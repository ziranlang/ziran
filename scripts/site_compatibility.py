"""Render the export check and pinned platform inventories on the coverage index."""

from html import escape
import json
from pathlib import Path
import subprocess
import sys


COVERAGE = Path(__file__).resolve().parents[1] / 'tests/coverage'
COMPATIBILITY = COVERAGE / 'compatibility'


def export_card(name, title):
    report, = json.loads(subprocess.check_output(
        [sys.executable, COMPATIBILITY / 'run.py', name, '--json']))
    lists = []
    for key, label in [('exposed', 'exposed'), ('absent', 'missing')]:
        names = report[key]
        if not names:
            continue
        items = ''.join(f'<li><code>{escape(symbol)}</code></li>' for symbol in names)
        lists.append(f'<details><summary>{len(names)} {label} exports</summary><ul>{items}</ul></details>')
    return f'''<article class="standard-card" id="{name}" aria-labelledby="{name}-title">
      <div class="card-heading"><h3 id="{name}-title">{title}</h3>
        <small class="muted">{escape(report['version'])}</small></div>
      <p><strong>{len(report['exposed'])} of {report['total']}</strong> names exposed</p>
      {''.join(lists)}</article>'''


def react_exports():
    return f'''<section id="exports" aria-labelledby="exports-title">
      <h2 id="exports-title">React Native and React DOM exports</h2>
      <p>These counts measure public names only. React Native requires both a C export and a TypeScript declaration. React DOM includes the main and client entry points. Expand a list to inspect each name.</p>
      <div class="standards-grid">
        {export_card('react-native', 'React Native')}
        {export_card('react-dom', 'React DOM')}
      </div>
      <p class="muted">Run <code>npm run coverage:compatibility</code> to reproduce the inventory. See <a href="/coverage/react">React behavior tests</a> for component interactions.</p>
    </section>'''


def platform_inventories():
    android = json.loads((COVERAGE / 'android/pin.json').read_text())
    entries = [('Android SDK', f"Android {android['android_version']} · API {android['api_level']}",
                sum(android['reference'].values()), 'public API entries')]
    for name, label, unit in [('android-ndk', 'Android NDK', 'symbols across four ABIs'),
                              ('linux', 'Linux', 'x86 syscall entries across three ABIs'),
                              ('windows', 'Windows', 'MinGW-w64 imports by archive')]:
        pin = json.loads((COMPATIBILITY / f'{name}.json').read_text())
        entries.append((label, pin['version'], pin['total'], unit))
    cards = ''.join(f'''<article class="standard-card">
        <div class="card-heading"><h3>{label}</h3></div>
        <small class="muted">{escape(version)}</small>
        <p><strong>{total:,}</strong> {unit}</p></article>'''
                    for label, version, total, unit in entries)
    return f'''<p>Platform inventories count entries in pinned toolchains. Behavior testing is pending for these entries.</p>
      <div class="standards-grid">{cards}</div>'''
