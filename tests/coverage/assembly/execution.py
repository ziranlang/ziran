"""Compare GNU x86-64 main routines with saved ZX images and native exports."""
import argparse
import datetime
import platform
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'website/scripts'))
import site_assembly as assembly
import site_reports as site


def run(*command, stdin=b''):
    # The checkout CLI can rebuild the compiler or runner before starting a program.
    timeout = 600 if command[0] == './ziran' else 30
    return subprocess.run(command, cwd=ROOT, capture_output=True, input=stdin, timeout=timeout)


def probe(source, expected, console):
    with TemporaryDirectory(prefix='assembly-zx-') as directory:
        work = Path(directory)
        path = work / 'input.s'
        reference = work / 'reference'
        image = work / 'image.zx'
        native = work / 'native'
        path.write_text(source)
        subprocess.run(['as', '--64', path, '-o', work / 'main.o'], check=True, timeout=30)
        subprocess.run(['cc', '-Wl,-z,noexecstack', work / 'main.o', '-o', reference], check=True, timeout=30)
        stdin = console['stdin'].encode('ascii')
        result = run(reference, stdin=stdin)
        if result.returncode != expected or result.stdout != console['stdout'].encode('latin-1') or result.stderr:
            raise ValueError(f'Unexpected system reference result {result} for {source}')
        evidence = {'source': source, 'reference': result.returncode, 'stdin': console['stdin'],
                    'reference_output': result.stdout.decode('latin-1')}
        for stage, command in (
            ('build', ['./ziran', 'build', path, '--target', 'zx', '-o', image]),
            ('zx', ['./ziran', 'run', image]),
            ('export', ['./ziran', 'build', image, '--target', 'native', '-o', native]),
            ('native', [native]),
        ):
            try:
                result = run(*command, stdin=stdin if stage in ('zx', 'native') else b'')
            except subprocess.TimeoutExpired:
                evidence[stage] = 'timeout'
                if stage == 'zx':
                    continue
                break
            # The checkout CLI may rebuild its own tools at any stage. An
            # interrupted SDK build says nothing about the instruction.
            if command[0] == './ziran' and result.returncode and b'make: ***' in result.stderr:
                raise RuntimeError(f'SDK rebuild failed during {stage}: {result.stderr[:500]!r}')
            evidence[stage] = result.returncode
            if stage in ('build', 'export') and result.returncode:
                # Retain the assembler's source diagnostic without temporary paths.
                prefix = f'ziran: {path}: expanded line '
                for line in result.stderr.decode(errors='replace').splitlines():
                    if line.startswith(prefix):
                        evidence['diagnostic'] = line[len(f'ziran: {path}: '):][:500]
                        break
                print(stage, result.stderr[:500], file=sys.stderr)
                break
            if stage == 'build':
                path.unlink()
                saved = image.read_bytes()
                if not saved:
                    raise ValueError('Empty ZX image')
            if stage in ('zx', 'native'):
                evidence[stage + '_output'] = result.stdout.decode('latin-1')
            if stage in ('zx', 'native') and result.stderr:
                evidence[stage] = f'{result.returncode} with unexpected output'
                print(stage, result.stdout[:250], result.stderr[:250], file=sys.stderr)
        if evidence.get('build') == 0 and image.read_bytes() != saved:
            raise ValueError('Saved image changed during execution or export')
        return evidence


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--publish', action='store_true', help='Refresh the report and Assembly cards')
    parser.add_argument('--check-saved', action='store_true', help='Audit saved results without running programs')
    args = parser.parse_args()
    key = assembly.EXECUTION
    if args.check_saved:
        saved = site.read_snapshot(key)[key]
        suite = assembly.execution_suite(saved['observations'], saved['utc'])
        if suite != saved:
            raise ValueError('Saved execution report differs from the probe inventory or observations')
    else:
        if sys.platform != 'linux' or platform.machine() != 'x86_64':
            raise SystemExit('Requires Linux x86-64')
        observations = {}
        for case, source, expected, _, _, console in assembly.programs():
            observations[case] = probe(source, expected, console)
            print(case, {k: v for k, v in observations[case].items() if k != 'source'}, flush=True)
        suite = assembly.execution_suite(observations, datetime.datetime.now(datetime.UTC).date().isoformat())
    if args.publish:
        catalog = site.saved_cards()
        for mode in assembly.MODES:
            assembly.render(site, catalog, mode, site.read_snapshot(mode)[mode])
        assembly.render_execution(site, catalog, suite)
        site.format_catalog(catalog, assembly.KEYS)
    counts = site.catalog_counts(key, suite)
    print(key, 'passed, failing, untested', counts)
    if any(counts[1:]):
        raise SystemExit('Incomplete assembly execution coverage')


if __name__ == '__main__':
    main()
