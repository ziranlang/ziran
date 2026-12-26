"""Supply export checks and platform inventories to the coverage card renderer."""

import json
from functools import partial
from pathlib import Path
import subprocess
import sys


COVERAGE = Path(__file__).resolve().parents[1] / 'tests/coverage'
COMPATIBILITY = COVERAGE / 'compatibility'


def export_reports():
    entries = json.loads((COMPATIBILITY / 'exports.json').read_text())
    for name, title in [('react-dom', 'React DOM')]:
        report, = json.loads(subprocess.check_output(
            [sys.executable, COMPATIBILITY / 'run.py', name, '--json']))
        report['entries'] = [entry for entry in entries if entry['name'].split('/')[0] == name]
        yield name, title, report


def platform_inventories():
    android = json.loads((COVERAGE / 'android/pin.json').read_text())
    level, revision = android['api_level'], android['platform_revision']
    sdk = (f'API {level} r{revision} (ZIP)',
           f'https://dl.google.com/android/repository/platform-{level}_r{revision:02}.zip')
    yield 'android', 'Android', sum(android['reference'].values()), 'Java APIs', sdk
    for name, label, scope in [('android-ndk', 'Android NDK', 'Native C APIs'),
                               ('linux', 'Linux', 'Syscall ABIs'),
                               ('windows', 'Windows', 'Win32 APIs')]:
        pin = json.loads((COMPATIBILITY / f'{name}.json').read_text())
        version = pin['version']
        if name == 'android-ndk':
            # Android publishes NDK releases by letter, the inventory records the build ID.
            release = {'28.2.13676358': 'r28c'}[version.split()[0]]
            reference = (f"{release} · {version.split(' ', 1)[1]}",
                         f'https://github.com/android/ndk/releases/tag/{release}')
        elif name == 'linux':
            reference = (f'UAPI {version}',
                         f'https://github.com/gregkh/linux/tree/v{version}/arch/x86/entry/syscalls')
        else:
            reference = (f'MinGW-w64 {version}',
                         f'https://github.com/mingw-w64/mingw-w64/tree/v{version}/mingw-w64-crt')
        yield name, label, pin['total'], scope, reference


def native_report(key, label, total, scope, *, card, tag, scorecard, page):
    """Produce both the catalog card and its linked evidence from one measurement."""
    import site_ndk
    import site_windows

    adapter, description = {
        'android-ndk': (site_ndk, 'Measured Android NDK math and libc behavior by CPU architecture.'),
        'windows': (site_windows, 'Measured Direct2D and DirectWrite behavior against recorded Windows results.'),
    }[key]
    report = adapter.read_report()
    counts = report['verified'], report['failed'], report['untested']
    if sum(counts) != total:
        raise ValueError(f'{label} evidence disagrees with its pinned inventory')
    category = 'System & platforms'
    blob = ' '.join((key, label, category, label, scope))
    page(key, label + ' API coverage', description, adapter.content(report, scorecard))
    return card(key, label, counts, tag_anchor=tag, category=category, scope=scope,
                url='/coverage/' + key, blob=blob)


def refresh_native():
    """Refresh only the two native reports, preserving concurrently measured suites."""
    import re
    import site_coverage as site

    index = site.SITE / 'coverage.html'
    catalog = index.read_text()
    pages = [index]
    for key, label, total, scope, reference in platform_inventories():
        if key not in ('windows', 'android-ndk'):
            continue
        tag = site.reference_tag_anchor(key, reference[1], f'{label} {reference[0]}')
        scorecard = partial(site.scorecard, reference=site.card_reference(label, *reference))
        entry = native_report(key, label, total, scope, card=site.catalog_card,
                              tag=tag, scorecard=scorecard, page=site.write_page)
        catalog, replaced = re.subn(rf'<article\s+id="{key}-card".*?</article>',
                                    lambda _: entry, catalog, flags=re.S)
        if replaced != 1:
            raise ValueError(f'Expected one {label} card')
        pages.append(site.SITE / 'coverage' / f'{key}.html')
    index.write_text(catalog)
    subprocess.run([site.ROOT / 'node_modules/.bin/prettier', '--write', *pages],
                   check=True, cwd=site.ROOT)


if __name__ == '__main__':
    refresh_native()
