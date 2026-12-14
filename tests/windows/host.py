"""Run the portable platform contract tests natively on a POSIX host.

The same C contract sources that tests/windows/run.py builds with a real
Windows GCC compile here against src/platform/posix, so both backends are
checked from one source of truth. All artifacts stay in a private temporary
directory that is removed afterwards. """
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]

CONTRACTS = {
    'files': ['tests/windows/files.c', 'src/platform/files.c',
              'src/platform/posix/files.c', 'src/platform/posix/process.c'],
    'process': ['tests/windows/process.c', 'src/platform/posix/process.c'],
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', default=os.getenv('CC', 'cc'))
    args = parser.parse_args()
    if os.name == 'nt':
        parser.error('POSIX contract tests belong on POSIX hosts; use run.py on Windows')
    with tempfile.TemporaryDirectory(prefix='ziran-posix-contracts-') as scratch:
        work = Path(scratch)
        for name, sources in CONTRACTS.items():
            binary = work / name
            subprocess.run([args.cc, '-std=gnu11', '-Wall', '-Wextra',
                            '-Wno-format-truncation', f'-I{ROOT / "src"}',
                            '-o', str(binary), *(str(ROOT / s) for s in sources)],
                           check=True)
            result = subprocess.run([str(binary)], cwd=work, timeout=120,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            output = result.stdout.decode('utf-8', 'replace').replace('\r\n', '\n')
            print(output, end='')
            if result.returncode != 0:
                raise SystemExit(f'{name} contract tests exited {result.returncode}')
    print('POSIX platform contract tests passed')


if __name__ == '__main__':
    main()
