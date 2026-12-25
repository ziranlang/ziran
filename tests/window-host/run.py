"""Check Linux window import resolution without creating a visible window."""

import argparse
import json
import os
from pathlib import Path
import resource
import shutil
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = Path.cwd()
BUILD = Path(os.environ.get('BUILD_DIR', ROOT / 'build')).resolve()


def run(*args, error=None, cwd=ROOT):
    result = subprocess.run(args, cwd=cwd, capture_output=True, text=True, timeout=120)
    if error is not None:
        if result.returncode == 0 or error not in result.stderr:
            raise AssertionError((args, result.returncode, result.stdout, result.stderr))
    elif result.returncode != 0:
        raise RuntimeError(result.stderr[-2000:])
    return result.stdout


def check_service(project):
    # An explicitly unavailable provider still declares a callable contract.
    project.mkdir()
    provider = project / 'provider'
    provider.mkdir()
    manifest = provider / 'service.json'
    manifest.write_text(json.dumps({'prepare': 'probe_prepare', 'native': None, 'web': None}))
    (project / 'ziran.toml').write_text(
        '[app]\nsource = "main.ts"\n[services]\nprobe = "provider"\n[dependencies]\n'
    )
    source = project / 'main.ts'
    body = ('import { print, service, valueService } from "ziran";\n'
            'export function main() {\n'
            '  print(service("probe")("status") === undefined);\n'
            '  print(valueService("probe")({}) === undefined);\n'
            '}\n')
    source.write_text(body)
    cli = ROOT / 'ziran'
    run(cli, 'update', cwd=project)
    assert run(cli, 'run', source.name, cwd=project).splitlines() == ['true', 'true']
    source.write_text(body.replace('"probe"', '"probe-extra"'))
    run(cli, 'run', source.name, cwd=project, error='host service probe-extra is missing')
    source.write_text(body)
    for descriptor in [{'web': None}, {'native': False}]:
        manifest.write_text(json.dumps(descriptor))
        run(cli, 'run', source.name, cwd=project, error='host service probe has no native provider')
    manifest.unlink()
    run(cli, 'run', source.name, cwd=project, error='declared service probe is missing its service.json')
    print('Explicitly unbound, undeclared, malformed and missing service checks passed')


def check(directory, web):
    # Only ship the runner and the view. A misclassified import would request
    # zx-modules.so before the host could execute even the first query.
    for name in ('ziran-run', 'zx-view.so'):
        shutil.copy2(BUILD / name, directory / name)
    runner = directory / 'ziran-run'
    source = HERE / 'app.tsx'
    image = directory / 'app.zx'
    run('./ziran', 'build', source, '-o', image)
    assert json.loads(run(runner, '--call', 'beforeOpen', '[]', image)) == [True, True]
    values = json.loads(run(runner, '--call', 'requests', '[]', image))
    assert len(values) == 6 and all(value is False for value in values), values
    for function, operation in [('tilt', 'tilt'), ('accessibility', 'accessibilityEnabled'),
                                ('configure', 'pictureInPicture')]:
        run(runner, '--call', function, '[]', image,
            error=f'window.{operation} is unavailable on this host')
    run(runner, '--call', 'invalidPlayback', '[]', image,
        error='window.backgroundPlayback requires an enabled flag, status and listener')

    if web:
        package = directory / 'web'
        run('./ziran', 'build', image, '--target', 'web', '-o', package)
        print(run('node', HERE / 'web.mjs', image, package).strip())

    # Unknown names in uncalled functions must still fail before requests().
    # A descriptor specifies no providers, just like an empty provider set
    # passed by the compiler. This isolates prelink from library discovery.
    config = directory / 'launch.json'
    config.write_text(json.dumps({'libraries': []}))
    unknown = directory / 'unknown.tsx'
    unknown.write_text(source.read_text().replace('window.tilt', 'window.tiltExtra'))
    run('./ziran', 'build', unknown, '-o', image)
    run(runner, '--call', 'requests', '[]', '--config', config, image,
        error='unlinked native window.tiltExtra)')

    headless = directory / 'headless.ts'
    headless.write_text(source.read_text().split('export default function App()')[0])
    run('./ziran', 'build', headless, '-o', image)
    run(runner, '--call', 'requests', '[]', image,
        error='unlinked native window.pictureInPictureAvailable)')
    print('Linux window requests, unsupported operations and strict prelink passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--web', action='store_true', help='Also run the same image in Chromium')
    options = parser.parse_args()
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    subprocess.run(['make', '-s', '-j1', f'BUILD_DIR={BUILD}', BUILD / 'ziran-compile',
                    BUILD / 'ziran-run', BUILD / 'zx-view.so'], check=True)
    with tempfile.TemporaryDirectory(prefix='zx-window-') as temporary:
        check(Path(temporary), options.web)
        check_service(Path(temporary) / 'optional')
