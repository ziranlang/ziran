"""Check the Linux launch ABI against a real string-service consumer."""
import json
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[2]
BUILD = Path(os.environ.get('BUILD_DIR', ROOT / 'build')).resolve()
TESTS = Path(__file__).parent.resolve()

with TemporaryDirectory(prefix='zx-service-') as directory:
    work = Path(directory)
    config = work / 'launch.json'
    image = work / 'service.zx'
    subprocess.run([ROOT / 'ziran', 'build', TESTS / 'buffer-service.ts', '-o', image],
                   cwd=ROOT, check=True)

    def provider(name, *sources):
        subprocess.run(['cc', '-shared', '-fPIC', '-Isrc', '-Imodules/host', *sources,
                        '-o', work / name], cwd=ROOT, check=True)

    def check(path, entry, string_service, error=None):
        library = dict(path=path, name='echo', entry=entry, stringService=string_service)
        config.write_text(json.dumps(dict(libraries=[library])))
        result = subprocess.run([BUILD / 'ziran-run', '--config', config, image],
                                capture_output=True, text=True, timeout=10)
        if error:
            assert result.returncode and error in result.stderr, result
        else:
            assert result.returncode == 0 and result.stdout.splitlines() == ['héllo', 'again'], result

    source = TESTS / 'buffer-service.c'
    provider('echo.so', source)
    check('echo.so', 'zx_c_service_v1', True)
    check('echo.so', 'zx_c_service_v1', False, 'invalid buffer service entry')
    provider('indirect.so', '-Wl,--no-as-needed', work / 'echo.so')
    check('indirect.so', 'zx_c_service_v1', True, 'invalid buffer service entry')
    legacy = '-Dzx_c_service_v1=echo_legacy'
    provider('legacy.so', legacy, source, 'src/zx/provider_abi.c')
    check('legacy.so', 'echo_legacy', True)
    provider('unverified.so', legacy, source)
    check('unverified.so', 'echo_legacy', True, 'does not match the runner ABI')
    mismatch = work / 'mismatch.c'
    mismatch.write_text('#include "zx/native_abi.h"\n'
                        'int zx_provider_abi_v1(const uint32_t *layout, size_t bytes) {\n'
                        '  return bytes == sizeof zx_native_layout && layout[0] == zx_native_layout[0] + 1;\n'
                        '}\n')
    provider('mismatch.so', legacy, source, mismatch)
    check('mismatch.so', 'echo_legacy', True, 'does not match the runner ABI')
    print('PASS buffer-only and legacy service contracts')
