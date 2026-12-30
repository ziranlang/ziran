#!/usr/bin/env python3
"""Web services in a program with a page: crypto.subtle, locks, storage, WebGL, streams."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def check(name, **more):
    source = ROOT / f'tests/zx-image/{name}.mjs'
    expected = source.with_suffix('.txt').read_text().splitlines()
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), **more)
    with tempfile.TemporaryDirectory(prefix='web-services-') as temp:
        image = Path(temp, 'program.zx')
        subprocess.run([ROOT / 'build/ziran-compile', 'source', source, '-o', image],
                       env=env, check=True)
        done = subprocess.run([ROOT / 'build/ziran-run', image], env=env, text=True,
                              capture_output=True, timeout=120)
    actual = done.stdout.splitlines()
    for i, line in enumerate(expected):
        if actual[i:i + 1] != [line]:
            raise SystemExit(f'line {i + 1}: expected {line!r}, got {actual[i:i + 1]}\n'
                             + done.stderr)
    if done.returncode or len(actual) != len(expected):
        raise SystemExit(f'exit {done.returncode}: {done.stderr or actual[len(expected):]}')
    print(f'PASS {len(expected)} lines of {name}')


if __name__ == '__main__':
    check('web_small')
    check('web_crypto')
    check('web_locks')
    check('web_gl')
    check('web_streams')
    check('web_bodies')
    check('web_indexed_db')
    check('web_observers')
    check('web_scheduler')
    check('web_addresses')
    check('web_caches')
    check('web_platform')
    check('web_audio_live')
    check('web_codecs')
    check('web_rtc')
    check('web_page_facts')
    check('web_assembly')
    check('web_xslt')
    check('web_address', ZIRAN_HTML_ADDRESS='http://127.0.0.1:9/app/')
    with tempfile.NamedTemporaryFile('w') as keys:
        keys.write('key a\n')
        keys.flush()
        check('web_input_timing', ZIRAN_HTML_ADDRESS='http://127.0.0.1:9/', ZIRAN_HTML_INPUT=keys.name)
    check('web_image_decoder')
    check('web_image_capture')
    check('web_media_files')
    check('web_recorder')
    check('web_media_keys')
    check('web_audio_worklet')
