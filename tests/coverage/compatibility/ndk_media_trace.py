"""Diagnose media postconditions without writing benchmark or coverage data."""

import argparse
from pathlib import Path
import subprocess
import tempfile
from types import SimpleNamespace

from native import inventory
import ndk_behavior as behavior
import ndk_datasource_reference as datasource
import ndk_extractor_reference as extractor
import ndk_g711_reference as g711
import ndk_mediaformat_reference as media
import ndk_targets as targets


REFERENCES = {'extractor': extractor, 'datasource': datasource, 'g711': g711}

# Wrappers make one call each. In particular, never peek at the next sample to
# diagnose advance, or dequeue another buffer to inspect a codec status.
WAVE = r'''
#include <media/NdkMediaExtractor.h>
static media_status_t trace_selectTrack(AMediaExtractor *e, size_t index) {
    printf("select %d\n", (int)index);
    media_status_t status = AMediaExtractor_selectTrack(e, index);
    printf("selected %d\n", (int)status);
    return status;
}
static media_status_t trace_delete(AMediaExtractor *e) {
    printf("deleting extractor\n");
    media_status_t status = AMediaExtractor_delete(e);
    printf("deleted %d\n", (int)status);
    return status;
}
static bool trace_advance(AMediaExtractor *e) {
    bool ok = AMediaExtractor_advance(e);
    printf("advance %d\n", (int)ok);
    return ok;
}
static media_status_t trace_seekTo(AMediaExtractor *e, int64_t us, SeekMode mode) {
    media_status_t status = AMediaExtractor_seekTo(e, us, mode);
    printf("seek %lld mode %d status %d\n", (long long)us, (int)mode, (int)status);
    return status;
}
static int64_t trace_getSampleTime(AMediaExtractor *e) {
    int64_t us = AMediaExtractor_getSampleTime(e);
    printf("time %lld\n", (long long)us);
    return us;
}
static ssize_t trace_readSampleData(AMediaExtractor *e, uint8_t *p, size_t capacity) {
    printf("reading sample\n");
    ssize_t n = AMediaExtractor_readSampleData(e, p, capacity);
    printf("read capacity %d returned %d", (int)capacity, (int)n);
    if (n > 0 && (size_t)n <= capacity) {
        printf(" first %d last %d", (int)p[0], (int)p[n - 1]);
    }
    printf("\n");
    return n;
}
'''

DESCRIPTOR = r'''
static media_status_t trace_setDataSourceFd(AMediaExtractor *e, int fd, off64_t start, off64_t size) {
    printf("bind offset %lld size %lld\n", (long long)start, (long long)size);
    media_status_t status = AMediaExtractor_setDataSourceFd(e, fd, start, size);
    printf("bound %d\n", (int)status);
    return status;
}
static ssize_t trace_getSampleSize(AMediaExtractor *e) {
    printf("query sample size\n");
    ssize_t size = AMediaExtractor_getSampleSize(e);
    printf("sample size %d\n", (int)size);
    return size;
}
'''

CALLBACK = r'''
static ssize_t supply(void *opaque, off64_t offset, void *buffer, size_t n) {
    ssize_t result = trace_supply(opaque, offset, buffer, n);
    printf("callback offset %lld requested %d returned %d\n", (long long)offset, (int)n, (int)result);
    return result;
}
'''

CODEC = r'''
#include <media/NdkMediaCodec.h>
static media_status_t trace_releaseOutputBuffer(AMediaCodec *c, size_t i, bool render) {
    media_status_t status = AMediaCodec_releaseOutputBuffer(c, i, render);
    printf("release %d status %d\n", (int)i, (int)status);
    return status;
}
static media_status_t trace_flush(AMediaCodec *c) {
    media_status_t status = AMediaCodec_flush(c);
    printf("flush %d\n", (int)status);
    return status;
}
static ssize_t trace_dequeueInputBuffer(AMediaCodec *c, int64_t wait) {
    ssize_t i = AMediaCodec_dequeueInputBuffer(c, wait);
    printf("input %d\n", (int)i);
    return i;
}
static media_status_t trace_queueInputBuffer(AMediaCodec *c, size_t i, off_t offset,
                                            size_t n, uint64_t pts, uint32_t flags) {
    media_status_t status = AMediaCodec_queueInputBuffer(c, i, offset, n, pts, flags);
    printf("queue %d size %d time %lld flags %d status %d\n", (int)i, (int)n,
           (long long)pts, (int)flags, (int)status);
    return status;
}
static ssize_t trace_dequeueOutputBuffer(AMediaCodec *c, AMediaCodecBufferInfo *info, int64_t wait) {
    ssize_t i = AMediaCodec_dequeueOutputBuffer(c, info, wait);
    printf("output %d", (int)i);
    if (i >= 0) {
        printf(" offset %d size %d time %lld flags %d", (int)info->offset, (int)info->size,
               (long long)info->presentationTimeUs, (int)info->flags);
    }
    printf("\n");
    return i;
}
'''


def instrument(declarations, old, new):
    if declarations.count(old) != 1:
        raise ValueError(f'Expected one diagnostic site: {old}')
    return declarations.replace(old, new)


def trace_pcm(declarations):
    # Use the verifier's own pointer and index. The buffer belongs to the
    # client only until release, and a second lookup could mask a failure.
    declarations = instrument(declarations, 'if (!out) return 0;',
                              r'if (!out) { printf("missing PCM buffer\n"); return 0; }')
    mismatch = 'if (out[j] != pcm[(j + 2 * seed) % 512])'
    return instrument(declarations, mismatch + ' return 0;', mismatch + r''' {
        printf("PCM seed %d byte %d expected %d got %d\n", seed, j,
               (int)pcm[(j + 2 * seed) % 512], (int)out[j]);
        return 0;
    }
    printf("PCM seed %d matched 512 bytes\n", seed);''')


def cases(ref):
    for name, group in ref.probe.groups().items():
        for label, body in group.items():
            yield name, label, body


def program(ref, device=False):
    # Keep the original grouped order, including the two codec runs that
    # populate results for all later checks. Only the diagnostic has a timer.
    preamble, main = ref.probe.program().split('int main(void) {')
    includes, declarations = preamble.split('#include <errno.h>\n')
    code = [includes, '#include <errno.h>']
    if device:
        code.append('#include <unistd.h>')
    if ref is g711:
        code.append(CODEC)
        declarations = trace_pcm(declarations)
        prefix = 'AMediaCodec_'
        methods = ('flush', 'dequeueInputBuffer', 'queueInputBuffer', 'dequeueOutputBuffer', 'releaseOutputBuffer')
    else:
        code.append(WAVE)
        prefix = 'AMediaExtractor_'
        methods = ('advance', 'seekTo', 'getSampleTime', 'readSampleData', 'delete', 'selectTrack')
        if ref is extractor:
            code.append(DESCRIPTOR)
            methods += ('setDataSourceFd', 'getSampleSize')
        else:
            declarations = instrument(declarations, 'static ssize_t supply(', 'static ssize_t trace_supply(')
            after = 'static ssize_t unavailable('
            declarations = instrument(declarations, after, CALLBACK + after)
    lines = [declarations, 'int main(void) {']
    if device:
        lines.append('    setbuf(stdout, NULL); alarm(20);')
    for i, (_, _, body) in enumerate(cases(ref)):
        _, matched, main = main.partition(body)
        if not matched:
            raise ValueError('Trace body differs from the media probe')
        lines.extend([f'    printf("begin {i}\\n");', '    { int ok = 0;', body,
                      f'      printf("end {i} %d\\n", ok); }}'])
    lines.extend(['    return 0;', '}', ''])
    text = '\n'.join(lines)
    for method in methods:
        call = prefix + method + '('
        if call not in text:
            raise ValueError(f'Missing diagnostic call {call}')
        text = text.replace(call, 'trace_' + method + '(')
    return '\n'.join([*code, text])


def describe(ref, text):
    """Preserve progress up to the last started check, including on timeout."""
    labels = list(cases(ref))
    count = 0
    active = False
    failures = []
    for line in text.splitlines():
        if line == f'begin {count}' and not active and count < len(labels):
            name, label, _ = labels[count]
            print(line, name, label)
            active = True
        elif active and line in (f'end {count} 0', f'end {count} 1'):
            if line.endswith(' 0'):
                failures.append(count)
            print(line)
            count += 1
            active = False
        elif active and not line.startswith(('begin ', 'end ')):
            print(' ', line)
        else:
            raise ValueError(f'Unexpected trace at case {count}: {line}')
    if count != len(labels):
        raise ValueError(f'Incomplete trace at case {count}: {labels[count][:2]}')
    if failures:
        raise ValueError(f'Failed trace cases: {failures}')


def run_device(ref, exe):
    try:
        output, _, device = targets.moto_runs(exe, 0)
    except (subprocess.CalledProcessError, subprocess.TimeoutExpired) as failure:
        # TimeoutExpired may carry bytes even when ADB was started in text mode.
        text = failure.stdout
        if isinstance(text, bytes):
            text = text.decode(errors='replace')
        if text and text.startswith('begin '):
            describe(ref, text)
        raise
    if device['api'] != 28:
        raise ValueError('Expected Android API 28')
    describe(ref, output[targets.ARM])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('suite', choices=REFERENCES)
    parser.add_argument('--moto', action='store_true', help='run once on the reserved physical Moto instead of ZX')
    args = parser.parse_args()
    ref = REFERENCES[args.suite]
    pin = inventory('android-ndk', symbols=True)
    source = program(ref, True)
    if ref is not g711:
        middle = len(list(cases(ref))) // 2
        source = extractor.split_sessions(source, f'    printf("begin {middle}\\n");')
    trace = SimpleNamespace(__name__='ndk_trace', groups=ref.probe.groups, program=lambda: source)
    with tempfile.TemporaryDirectory(prefix='ndk-media-trace-') as directory:
        root = Path(directory)
        exe = media.build_media(ref.toolchain(pin), root, pin, trace, ref.NDK_FILES, ref.HELPERS, set())
        if args.moto:
            run_device(ref, exe)
        else:
            source, image = root / 'guest.c', root / 'guest.zx'
            source.write_text(program(ref))
            behavior.command(behavior.COMPILER, 'source', source, '-o', image)
            describe(ref, subprocess.check_output([behavior.RUNNER, image], cwd=root, text=True, timeout=30))


if __name__ == '__main__':
    main()
