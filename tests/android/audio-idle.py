#!/usr/bin/env python3
"""Lightweight host regressions; uses installed NDK declarations, no device."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import resource
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
BASELINE = '8bb1b0aeb252e830ce15485d002720363ee95530'


def run(command):
    subprocess.run(command, cwd=ROOT, check=True, timeout=30)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--baseline', action='store_true')
    parser.add_argument('--baseline-mixer', action='store_true')
    parser.add_argument('--baseline-queue', action='store_true')
    parser.add_argument('--benchmark', action='store_true', help='Measure pinned baseline vs working tree, no device')
    parser.add_argument('--repeats', type=int, default=3)
    args = parser.parse_args()
    if args.baseline_queue:
        args.baseline_mixer = True
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    sdk = Path(os.environ.get('ANDROID_SDK_ROOT', Path.home() / 'Android/Sdk'))
    headers = sorted(sdk.glob('ndk/*/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include/aaudio'))
    if not headers:
        raise SystemExit('Installed Android NDK AAudio headers required')
    with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR')) as directory:
        work = Path(directory)
        (work / 'aaudio').symlink_to(headers[-1], target_is_directory=True)
        common = ['cc', '-std=c99', '-D_POSIX_C_SOURCE=200809L', '-pthread', '-I', str(work)]
        source = ROOT / 'tests/android/audio-idle.c'
        options = ['-D__INTRODUCED_IN(x)=', '-D_Nullable=', '-D_Nonnull=', '-D_Null_unspecified=']
        if args.benchmark:
            if not 1 <= args.repeats <= 10:
                raise SystemExit('Use 1 to 10 bounded repetitions')
            measurements = []
            for version in ('baseline', 'fixed'):
                defines = ['-O2', '-DAUDIO_BENCHMARK', '-Imodules/audio']
                if version == 'baseline':
                    defines += ['-DAUDIO_BASELINE']
                    for file, macro in [('native.c', 'AUDIO_NATIVE_SOURCE'), ('android_sink.c', 'AUDIO_SINK_SOURCE')]:
                        old = work / file
                        old.write_bytes(subprocess.check_output(['git', '-C', 'modules/audio', 'show', f'{BASELINE}:{file}'], cwd=ROOT))
                        defines += [f'-D{macro}="{old}"']
                sink = work / f'sink-{version}'
                mixer = work / f'mixer-{version}'
                run(common + options + defines + [str(source), '-o', str(sink), '-ldl'])
                run(common + defines + ['-ffunction-sections', '-fdata-sections', '-Isrc', '-Imodules/files', '-Imodules/host',
                    'tests/android/audio-mixer-idle.c', '-Wl,--gc-sections', '-o', str(mixer), '-lm'])
                for repeat in range(args.repeats):
                    for binary in (mixer, sink):
                        output = subprocess.check_output([str(binary)], cwd=ROOT, text=True, timeout=8)
                        for line in output.splitlines():
                            row = json.loads(line)
                            row['repeat'] = repeat + 1
                            measurements.append(row)
                            print(json.dumps(row), flush=True)
            files = ['native.c', 'android_sink.c']
            report = {
                'method': 'Production mixer on Linux with host-paced 480-frame writes every 10ms; CLOCK_THREAD_CPUTIME_ID via pthread_getcpuclockid; 500ms windows. AAudio callback body is production code under a controlled host driver with 50 480-frame opportunities/500ms. No Android device or kill reproduction.',
                'inputs': 'One paused voice with retained PCM; one drained queue with zero parts; one active looping PCM voice. Stereo samples alternate 0.25/-0.5. Mixer CPU excludes controller, compilation, and post-window shutdown; callback CPU measures production drain body including clock sampling overhead. Paced sink wakeups count completed/emitted write calls, not kernel scheduler events.',
                'host': platform.platform(),
                'compiler': subprocess.check_output(['cc', '--version'], text=True).splitlines()[0],
                'optimization': '-O2',
                'baseline_audio_commit': BASELINE,
                'fixed_sha256': {file: hashlib.sha256((ROOT / 'modules/audio' / file).read_bytes()).hexdigest() for file in files},
                'measurements': measurements,
            }
            target = ROOT / 'tests/benchmarks/modules/audio-idle.json'
            target.write_text(json.dumps(report, indent=2) + '\n')
            print(f'Saved {target.relative_to(ROOT)}', flush=True)
            return
        if args.baseline:
            previous = subprocess.check_output(['git', '-C', 'modules/audio', 'show', f'{BASELINE}:android_sink.c'], cwd=ROOT)
            old = work / 'android_sink.c'
            old.write_bytes(previous)
            options += ['-DAUDIO_BASELINE', f'-DAUDIO_SINK_SOURCE="{old}"', '-I', str(ROOT / 'modules/audio')]
        if not args.baseline_mixer:
            run(common + options + [str(source), '-o', str(work / 'sink'), '-ldl'])
            run([str(work / 'sink')])
        if not args.baseline:
            mixer_options = ['-Imodules/audio']
            if args.baseline_queue:
                mixer_options += ['-DAUDIO_QUEUE_ONLY']
            if args.baseline_mixer:
                previous = subprocess.check_output(['git', '-C', 'modules/audio', 'show', f'{BASELINE}:native.c'], cwd=ROOT)
                old = work / 'native.c'
                old.write_bytes(previous)
                mixer_options += ['-DAUDIO_BASELINE', f'-DAUDIO_NATIVE_SOURCE="{old}"']
            run(common + mixer_options + ['-ffunction-sections', '-fdata-sections', '-Isrc', '-Imodules/files', '-Imodules/host',
                          'tests/android/audio-mixer-idle.c', '-Wl,--gc-sections', '-o', str(work / 'mixer'), '-lm'])
            run([str(work / 'mixer')])


if __name__ == '__main__':
    main()
