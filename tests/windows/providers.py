"""Exercise the Windows provider cache, DLL imports and relocatable launch files."""
import json
from pathlib import Path
import shutil


def run_provider_tests(root, work, path, run, cc, image):
    fixtures = Path(__file__).parent
    compiler = root / 'build' / 'ziran-compile.exe'
    module = work / 'project math' / 'math'
    module.mkdir(parents=True)
    shutil.copyfile(fixtures / 'provider.c', module / 'provider.c')
    descriptor = {'register': 'zx_math_register', 'windows': {'sources': ['provider.c']}}
    (module / 'native.json').write_text(json.dumps(descriptor), encoding='utf-8')
    source = module / 'main.ts'
    source.write_text('import { native, print } from "ziran";\n'
                      'const twice: (value: number) => number = native("math.twice");\n'
                      'print(twice(21));\n', encoding='utf-8')
    assert run(compiler, 'run', path(source)).splitlines() == ['project math', '42']
    package = work / 'provider package'
    run(compiler, 'package', path(source), '-o', path(package))
    config = json.loads((package / 'launch.json').read_text(encoding='utf-8'))
    provider, = config['libraries']
    assert provider['entry'] == 'zx_math_register'
    dll = package / provider['path']
    assert dll.parent == package / 'providers' and dll.suffix == '.dll'

    # Load the importing client first. Its dependency must resolve beside it,
    # even when the process starts outside the relocated package directory.
    client = package / 'providers' / 'client.dll'
    run(cc, '-std=gnu11', '-shared', '-static', '-Wl,--export-all-symbols',
        '-I', path(root / 'src'), path(fixtures / 'provider_client.c'), path(dll),
        path(root / 'build' / 'libziran-run.a'), '-o', path(client))
    entry = {'path': r'providers\client.dll', 'name': 'client', 'entry': 'client_prepare'}
    config['libraries'].insert(0, entry)
    config['root'] = 'assets'
    (package / 'assets').mkdir()
    (package / 'assets' / 'marker').touch()
    moved = work / 'relocated DLLs 世界'
    package.rename(moved)
    runner = moved / 'ziran-run.exe'
    launch = moved / 'launch.json'
    launch.write_text(json.dumps(config), encoding='utf-8')
    env = {'ZIRAN_RUN_CONFIG': path(launch).replace('/', '\\')}
    # Direct launches still have the original statically linked math module.
    assert run(runner, path(moved / config['image'])).strip() == '42'
    expected = ['linked client', 'project math', '42']
    assert run(runner, extra=env).splitlines() == expected
    assert run(runner, '--config', path(launch),
               extra={'ZIRAN_RUN_CONFIG': 'missing.json'}).splitlines() == expected
    # An explicit image overrides the default without changing the provider root.
    output = run(runner, '--call', 'answer', '[2]', path(image), extra=env)
    assert output.splitlines() == [*expected[:2], 'Windows Ω 世界', '42'], output
    entry['ui'] = True
    launch.write_text(json.dumps(config), encoding='utf-8')
    run(runner, extra=env, success=False)
    del entry['ui']
    entry['entry'] = 'missing_entry'
    launch.write_text(json.dumps(config), encoding='utf-8')
    run(runner, extra=env, success=False)
    # Listing exports must not execute providers, even with an invalid entry.
    assert 'answer' in json.loads(run(runner, '--exports', path(image), extra=env))
    print('Windows provider DLLs, built-in overrides and relocated dependencies passed')
