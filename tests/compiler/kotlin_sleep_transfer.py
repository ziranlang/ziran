"""Run python3 -B tests/compiler/kotlin_sleep_transfer.py ../../kryon/sleep.

Use --jvm to check the complete and incomplete expressions on Kotlin/JVM alone.
"""

import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile
from textwrap import dedent, indent

from kotlin_package import check
from kotlin_sleep import declaration, run_jvm


def fixtures(sleep, scratch):
    diary = sleep / 'src/main/java/xyz/waozi/sleep/DiaryTools.kt'
    lines = diary.read_text().splitlines()
    enum = declaration(lines, 'private enum class DiaryTransfer ')
    files = declaration(lines, 'fun DiaryFiles(').splitlines()
    # The catch expression needs neither Android file access nor Compose state.
    start, = [i for i, line in enumerate(files) if line.strip() == 'when (action) {']
    end = files.index(files[start].split('when')[0] + '}', start + 1)
    expression = dedent('\n'.join(files[start:end + 1]))
    actions = re.findall(r'^\s*DiaryTransfer\.(\w+) ->', expression, re.MULTILINE)
    missing, = [line for line in expression.splitlines() if line.strip().startswith('DiaryTransfer.Restore ->')]
    calls = '\n'.join(f'    println(callback {{ transfer(DiaryTransfer.{action}) }})' for action in actions)
    body = f'''package xyz.waozi.sleep

{enum}

private fun callback(block: () -> String): String = block()

fun main() {{
    fun transfer(action: DiaryTransfer): String {{
        return callback {{
{indent(expression, '            ')}
        }}
    }}
{calls}
}}
'''
    complete = scratch / 'Transfer.kt'
    incomplete = scratch / 'MissingRestore.kt'
    complete.write_text(body)
    incomplete.write_text(body.replace(indent(missing, '            ') + '\n', '', 1))
    return complete, incomplete, len(actions)


def reference(complete, incomplete, count):
    scratch = complete.parent
    output = scratch / 'reference.txt'
    with output.open('wb') as out:
        run_jvm(complete, scratch, out)
    expected = output.read_text()
    if len(expected.splitlines()) != count:
        raise ValueError(f'Expected one JVM result per transfer, got {expected!r}')
    # run_jvm inherits stderr. Check the compiler diagnostic before accepting rejection.
    with tempfile.TemporaryFile() as errors:
        saved = os.dup(2)
        try:
            os.dup2(errors.fileno(), 2)
            run_jvm(incomplete, scratch, subprocess.DEVNULL)
        except subprocess.CalledProcessError as error:
            errors.seek(0)
            message = errors.read().decode()
            if error.returncode != 1 or "must be exhaustive" not in message or "'Restore'" not in message:
                raise ValueError(f'Unexpected Kotlin/JVM failure: {message}') from error
        else:
            raise ValueError('Kotlin/JVM accepted the missing Restore branch')
        finally:
            os.dup2(saved, 2)
            os.close(saved)
    print(f'PASS Kotlin/JVM ran {count} transfers and rejected missing Restore')
    return expected


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    parser.add_argument('--jvm', action='store_true')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='sleep-transfer-') as directory:
        complete, incomplete, count = fixtures(args.sleep, Path(directory))
        expected = reference(complete, incomplete, count)
        if not args.jvm:
            # Package compilation renames private classifiers before checking
            # branches. The other file's enum must never supply an action.
            other = Path(directory) / 'Other.kt'
            other.write_text('package xyz.waozi.sleep\nprivate enum class DiaryTransfer { Other }\n')
            failures = []
            for source, options in [(complete, dict(expected=expected)), (incomplete, dict(diagnostic='exhaustive'))]:
                for sources in ([source], [source, other]):
                    try:
                        check(sources, **options)
                    except (SystemExit, subprocess.CalledProcessError) as error:
                        failures.append(str(error))
            if failures:
                raise SystemExit('\n'.join(failures))


if __name__ == '__main__':
    main()
