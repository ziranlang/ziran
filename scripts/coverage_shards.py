"""Store ordered coverage rows separately from the static report and its scores."""

from hashlib import sha256
import json
from pathlib import Path

from coverage_provenance import original_input

SITE = Path(__file__).resolve().parents[1] / 'site'
LIMIT = 2_000_000


def encode(value):
    return json.dumps(value, ensure_ascii=False, separators=(',', ':')).encode()


def chunks(rows):
    batch = []
    size = 2
    for row in rows:
        data = encode(row)
        if len(data) + 2 > LIMIT:
            raise ValueError('Single coverage record exceeds shard size')
        if batch and size + len(data) + 1 > LIMIT:
            yield b'[' + b','.join(batch) + b']'
            batch = []
            size = 2
        size += len(data) + bool(batch)
        batch.append(data)
    if batch:
        yield b'[' + b','.join(batch) + b']'


def publish(name, suite, *, keys=('features', 'results')):
    directory = SITE / 'assets/coverage' / name
    directory.mkdir(exist_ok=True, parents=True)
    manifest = dict(suite)
    manifest['shards'] = {}
    current = set()
    for key in keys:
        if key not in manifest:
            continue
        urls = []
        for index, data in enumerate(chunks(manifest.pop(key))):
            file = directory / f'{key}-{index}.json'
            current.add(file)
            if not file.exists() or file.read_bytes() != data:
                file.write_bytes(data)
            urls.append(f'/{file.relative_to(SITE)}?v={sha256(data).hexdigest()[:16]}')
        manifest['shards'][key] = urls
        for obsolete in directory.glob(f'{key}-[0-9]*.json'):
            if obsolete not in current:
                obsolete.unlink()
    return manifest


def restore(suite, read=None):
    """Read current or historical evidence. Older snapshots stored rows inline."""
    for key, urls in suite.pop('shards', {}).items():
        rows = []
        for url in urls:
            path, version = url.lstrip('/').split('?v=')
            data = read(path) if read else (SITE / path).read_bytes()
            if sha256(data).hexdigest()[:16] != version:
                raise ValueError(f'Coverage shard digest mismatch: {path}')
            rows.extend(json.loads(data, object_hook=original_input))
        suite[key] = rows
    return suite


def restore_measurement(snapshot, name, read=None):
    """A combined explorer retains its original measurement for future comparisons."""
    if 'raw_suite' in snapshot:
        snapshot[name] = snapshot.pop('raw_suite')
    return restore(snapshot[name], read)
