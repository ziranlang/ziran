"""Run the pinned Android ViewDebug annotations on real fields and methods."""

from pathlib import Path
import tempfile

from runtime_annotations import HERE, compile_probe, execute, expected_calls, run

PROBE = 'ViewDebugProbe'
PREFIX = 'android/view/ViewDebug$'
OWNERS = ('CapturedViewProperty', 'ExportedProperty', 'FlagToString', 'IntToString')
# Two readings per element, plus access after mutating the returned arrays.
COUNTS = {'ExportedProperty#flagMapping': 3, 'ExportedProperty#mapping': 3,
          'ExportedProperty#indexMapping': 3, 'FlagToString#mask': 3,
          'IntToString#from': 4, 'IntToString#to': 4}


def verify(root):
    pin = run.load_pin()
    jar = run.resolve_jar(pin)
    run.verify(jar, pin)
    expected = expected_calls(jar, [PREFIX + k for k in OWNERS],
                              {PREFIX + k: v for k, v in COUNTS.items()}, 16)
    compile_probe(root, jar, HERE.parent / 'SdkProbeLoader.java', PROBE, expected)
    command = ['java', '-XX:ActiveProcessorCount=1', '-Xmx96m', '-cp', root,
               'SdkProbeLoader', jar, root, PROBE]
    execute(root, command, PROBE, expected)
    run.verify(jar, pin)
    print(len(expected), 'ViewDebug methods passed on the reference JVM,', sum(expected.values()), 'calls')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='sdk-view-debug-') as scratch:
        verify(Path(scratch))
