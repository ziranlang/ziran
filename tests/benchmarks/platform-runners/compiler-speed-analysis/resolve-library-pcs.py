"""Resolve sampled libc offsets with Debian debug data for its exact build ID."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def build_id(path):
    notes = subprocess.check_output(['readelf', '-n', path], text=True, stderr=subprocess.DEVNULL)
    value, = re.findall(r'Build ID: ([0-9a-f]+)', notes)
    return value


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path)
    parser.add_argument('library', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    if args.output.exists():
        parser.error('use a new output path')
    capture = json.loads(args.capture.read_text())
    assert capture['valid']
    objects = [o for row in capture['rows'] for process in row['processes']
               for o in process['objects'] if o['path'] == str(args.library)]
    assert objects and {o['sha256'] for o in objects} == {digest(args.library)}
    identity = build_id(args.library)
    url = 'https://debuginfod.debian.net/buildid/' + identity + '/debuginfo'
    result = dict(valid=False, url=url, build_id=identity, library_sha256=digest(args.library),
                  sample_file_sha256=digest(args.capture), driver_sha256=digest(Path(__file__)),
                  method='addr2line with exact-build-ID debug data; no compiler or library replacement')
    try:
        with tempfile.TemporaryDirectory(prefix='ziran-library-debug-') as temporary:
            debug = Path(temporary) / 'library.debug'
            subprocess.run(['curl', '--fail', '--location', '--max-time', '45', '--silent',
                            '--show-error', url, '--output', debug], check=True, timeout=50)
            assert build_id(debug) == identity
            result['debug_sha256'] = digest(debug)
            offsets = sorted({int(pc, 16) for obj in objects for pc in obj['addresses']})
            names = subprocess.check_output(['addr2line', '-f', '-C', '-e', debug],
                                            input=''.join(hex(pc) + '\n' for pc in offsets),
                                            text=True, timeout=30).splitlines()
            assert len(names) == 2 * len(offsets)
            result['addresses'] = {hex(pc): dict(function=names[2 * i], location=names[2 * i + 1])
                                   for i, pc in enumerate(offsets)}
            result['valid'] = True
    except Exception as error:
        result['error'] = repr(error)
        raise
    finally:
        with args.output.open('x') as stream:
            json.dump(result, stream, indent=2)
            stream.write('\n')
    print('Resolved', len(offsets), 'offsets with build ID', identity)


if __name__ == '__main__':
    main()
