#!/usr/bin/env python3
"""Verify production input/queue hooks and disabled Android C/Java code paths.

No APK, shared compiler rebuild or device is involved. Only physical GPU
presentation and the Android uptime source are host-test boundaries.
"""
import os
import difflib
from pathlib import Path
import re
import runpy
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def run(command, **kwargs):
    return subprocess.check_output(command, cwd=ROOT, text=True, timeout=90,
                                   **kwargs)


def queue(work):
    baseline = runpy.run_path(ROOT / 'tests/android/presentation-queue.py')
    def function(source, signature):
        pattern = r'\s+'.join(re.escape(part) for part in signature.split())
        match = re.search(pattern, source)
        assert match, signature
        return baseline['function'](source, match.group())
    gpu = (ROOT / 'src/platform/android/gpu.c').read_text()
    host = (ROOT / 'src/platform/android/zx_host.c').read_text()
    hooks = '\n'.join(function(host, signature) for signature in (
        'static void assert_runtime_owner(', 'int platform_apply(',
        'JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeInputTimingBegin(',
        'JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeInputTimingEnd(',
    ))
    production = '\n'.join(function(gpu, signature) for signature in (
        'static void wait_for_gpu(void) {', 'static void draw(void *unused) {', 'static ZxExecutor *executor(',
        'void android_gpu_submit(', 'static void finger_moved(', 'void android_gpu_finger(',
    ))
    prelude = r'''
#include <stdarg.h>
static const App *scene;
static unsigned scene_generation;
static AndroidInputTiming input_timing;
static pthread_t runtime_owner;
typedef void JNIEnv;
typedef void *jobject;
typedef long long jlong;
#define JNIEXPORT
#define JNICALL
int __android_log_print(int priority, const char *tag, const char *format, ...) {
  (void)priority; (void)tag;
  assert(!pthread_mutex_lock(&gpu.life));
  pthread_mutex_unlock(&gpu.life);
  assert(!pthread_mutex_lock(&gpu.lock));
  pthread_mutex_unlock(&gpu.lock);
  flockfile(stdout);
  va_list arguments;
  va_start(arguments, format);
  int count = vprintf(format, arguments);
  va_end(arguments);
  putchar('\n');
  funlockfile(stdout);
  return count;
}
'''
    harness = baseline['HARNESS'].replace('scene(', 'make_scene(')
    harness = harness.replace('PRODUCTION', prelude + hooks + production)
    harness = harness.replace('result->id = id;', r'''
  uint64_t now = android_input_now();
  uint64_t uptime = now / 1000000;
  Java_com_ziran_app_ZxActivity_runtimeInputTimingBegin(
      NULL, NULL, id, uptime, uptime, now, now);
  static App app;
  assert(!platform_apply(&app));
  Java_com_ziran_app_ZxActivity_runtimeInputTimingEnd(NULL, NULL);
  assert(android_input_capture(&input_timing) == (uint64_t)id);
  result->id = id;
''')
    harness = harness.replace('presented[count++] = gpu.current->id;', r'''
  assert(gpu.current_input == (uint64_t)gpu.current->id);
  uint64_t start = android_input_now();
  uint64_t end = android_input_now();
  android_input_swap(gpu.current_input, start, end, 1);
  presented[count++] = gpu.current->id;
''')
    harness = harness.replace('int main(void) {', '''int main(void) {
  runtime_owner = pthread_self();
  pthread_mutexattr_t attributes;
  assert(!pthread_mutexattr_init(&attributes));
  assert(!pthread_mutexattr_settype(&attributes, PTHREAD_MUTEX_ERRORCHECK));
  assert(!pthread_mutex_destroy(&gpu.life));
  assert(!pthread_mutex_destroy(&gpu.lock));
  assert(!pthread_mutex_init(&gpu.life, &attributes));
  assert(!pthread_mutex_init(&gpu.lock, &attributes));
  assert(!pthread_mutexattr_destroy(&attributes));''')
    for number in (1, 2, 3):
        harness = harness.replace(f'android_gpu_submit(make_scene({number}));',
                                  f'android_gpu_submit(make_scene({number}), {number});')
    harness = harness.replace('assert(destroyed[3] == 1);',
                              'assert(destroyed[3] == 1);\n'
                              '  platform_apply(NULL);\n'
                              '  assert(android_input_capture(&input_timing) == 0);\n'
                              '  assert(scene_generation == 4);')
    (work / 'android').mkdir()
    (work / 'android/log.h').write_text('#define ANDROID_LOG_INFO 4\n'
                                      'int __android_log_print(int, const char *, const char *, ...);\n')
    source = work / 'queue.c'
    source.write_text(harness)
    executable = work / 'queue'
    run(['cc', '-std=c99', '-D_GNU_SOURCE', '-O2', '-Wall', '-Wextra', '-Werror',
         '-pthread', '-Isrc', '-I' + str(work), '-DZIRAN_ANDROID_INPUT_TIMING=1',
         str(source), 'src/runtime/threading.c', 'src/platform/gpu/pace.c', '-lm', '-o', str(executable)])
    output = run([executable])
    collect = runpy.run_path(
        ROOT / 'tests/benchmarks/platform-runners/input_latency.py')['collect']
    events = collect(output.splitlines(True))['events']
    assert [event['outcome'] for event in events] == [
        'presented', 'not_presented', 'presented'], events
    assert events[1]['scenes'][0]['outcome'] == 'superseded'
    print('PASS real JNI/publication hooks and executor queue: IDs 1/3 swap, 2 superseded')


def native(work):
    sdk = Path(os.environ.get('ANDROID_SDK_ROOT', Path.home() / 'Android/Sdk'))
    ndk = Path(os.environ.get('ANDROID_NDK_HOME', sdk / 'ndk/28.2.13676358'))
    toolchain = ndk / 'toolchains/llvm/prebuilt/linux-x86_64/bin'
    for target in ('armv7a-linux-androideabi21', 'aarch64-linux-android21'):
        compiler = toolchain / (target + '-clang')
        for name in ('gpu.c', 'zx_host.c'):
            path = 'src/platform/android/' + name
            current = (ROOT / path).read_text()
            # Compile both inputs from stdin so source-file identity is equal.
            # Compare against the same renderer without the probes. A frozen
            # pre-instrumentation commit also lacks later input and GPU fixes.
            original = re.sub(r'^#if ZIRAN_ANDROID_INPUT_TIMING\n(.*?)^#endif\n',
                              lambda m: m[1].partition('#else\n')[2], current,
                              flags=re.M | re.S)
            original = re.sub(r'^ +android_input_(publish|drop|submit)\(.*?\);\n',
                              '', original, flags=re.M)
            assert 'android_input_' not in original
            outputs = {}
            for label, source, enabled in (('baseline', original, 0),
                                            ('disabled', current, 0),
                                            ('enabled', current, 1),
                                            ('combined', current, 1)):
                output = work / (target + '-' + name + '-' + label + '.ll')
                run([compiler, '-std=gnu11', '-O2', '-g0', '-S', '-emit-llvm',
                     '-Isrc', '-Imodules/host', '-iquote', 'src/platform/android',
                     '-DZIRAN_ANDROID_INPUT_TIMING=' + str(enabled),
                     '-DZIRAN_ANDROID_FRAME_TIMING=' + str(int(label == 'combined')),
                     '-x', 'c', '-', '-o', str(output)], input=source)
                # Inserting declarations moves assert's diagnostic line number.
                # Normalize only that source location, preserving all code.
                outputs[label] = re.sub(
                    r'(@__assert2\([^,\n]+, i32 noundef )[0-9]+',
                    r'\g<1>0', output.read_text())
            if outputs['baseline'] != outputs['disabled']:
                difference = '\n'.join(list(difflib.unified_diff(
                    outputs['baseline'].splitlines(),
                    outputs['disabled'].splitlines()))[:35])
                raise AssertionError((target, name, difference))
            assert 'ZX_INPUT' not in outputs['disabled'], (target, name)
            assert 'ZX_INPUT' in outputs['enabled'], (target, name)
            assert 'ZX_INPUT' in outputs['combined'], (target, name)
            if name == 'gpu.c' and 'frame_now' in current:
                assert 'ZX_FRAME' in outputs['combined'], target
                assert 'ZX_SCROLL' in outputs['combined'], target
                assert 'ZX_SCROLL' not in outputs['disabled'], target
                assert 'gpu_renderer_upload_times' in outputs['combined'], target
                assert 'gpu_renderer_upload_times' not in outputs['disabled'], target
                assert 'ZX_PHASE' in outputs['combined'] and 'ZX_PHASE' not in outputs['enabled'], target
                assert 'ZX_TOUCH' in outputs['combined'] and 'ZX_TOUCH' not in outputs['disabled'], target
        print('PASS ' + target + ': disabled native IR unchanged except assert locations')


def java(work):
    sdk = Path(os.environ.get('ANDROID_SDK_ROOT', Path.home() / 'Android/Sdk'))
    android = sdk / 'platforms/android-36/android.jar'
    sources = sorted(path for path in (ROOT / 'android/java').rglob('*.java')
                     if path.name != 'LoveActivity.java')
    timing = ROOT / 'android/java/com/ziran/app/InputTiming.java'
    # Exercise the build's exact opt-in source selection fragment.
    script = (ROOT / 'android/build.sh').read_text()
    start = script.index('if [ "${ZIRAN_ANDROID_INPUT_TIMING:-0}" = 1 ]; then\n',
                         script.index('>"$BUILD/java-sources"'))
    end = script.index('\nfi', start) + len('\nfi')
    generated = work / 'java-build'
    generated.mkdir()
    (generated / 'java-sources').write_text(''.join(str(path.relative_to(ROOT)) + '\n'
                                                  for path in sources))
    env = dict(os.environ, BUILD=str(generated), ZIRAN_ANDROID_INPUT_TIMING='1')
    run(['sh', '-eu', '-c', script[start:end]], env=env)
    enabled_sources = (generated / 'java-sources').read_text().splitlines()
    assert str(timing.relative_to(ROOT)) not in enabled_sources
    assert (generated / 'InputTiming.java').read_text() == timing.read_text().replace(
        'ENABLED = false', 'ENABLED = true')
    gplay = (ROOT / 'android/gplay.sh').read_text()
    start = gplay.index('if [ "${ZIRAN_ANDROID_INPUT_TIMING:-0}" = 1 ]; then\n')
    end = gplay.index('\nfi', start) + len('\nfi')
    staged = generated / 'src/main/java/com/ziran/app/InputTiming.java'
    staged.parent.mkdir(parents=True)
    for enabled in (0, 1):
        staged.write_text(timing.read_text())
        run(['sh', '-eu', '-c', gplay[start:end]], env=dict(
            os.environ, project=str(generated), ZIRAN_ANDROID_INPUT_TIMING=str(enabled)))
        assert staged.read_text() == timing.read_text().replace(
            'ENABLED = false', 'ENABLED = true' if enabled else 'ENABLED = false')
    print('PASS direct and gplay source staging use the same explicit timing switch')
    for label, inputs in (('disabled', list(map(str, sources))),
                           ('enabled', enabled_sources)):
        output = work / ('java-' + label)
        run(['javac', '-J-Xmx512m', '-classpath', str(android), '-d', str(output),
             *inputs])
        code = run(['javap', '-classpath', str(output), '-c', '-p',
                    'com.ziran.app.ZxActivity$SceneView'])
        if label == 'disabled':
            assert 'InputTiming' not in code
        else:
            assert 'InputTiming.wrap' in code
        print('PASS full Activity Java ' + label + ': timing branch ' +
              ('absent' if label == 'disabled' else 'present'))

    stub = work / 'SystemClock.java'
    stub.write_text('package android.os; public class SystemClock {\n'
                    '  public static long uptimeMillis() { return 12345; }\n}\n')
    probe = work / 'InputTimingProbe.java'
    probe.write_text('''package com.ziran.app;
public final class InputTimingProbe {
    static int actions, starts, ends;
    static long previous;
    static final RuntimeException failure = new RuntimeException("test");
    static void begin(long id, long event, long received, long before, long after) {
        if (id != previous + 1 || event != 12340 || received != 12345
            || before <= 0 || before > after)
            throw new AssertionError("invalid input bridge");
        previous = id;
        starts++;
    }
    public static void main(String[] args) {
        Runnable normal = InputTiming.wrap(() -> actions++, 12340,
            InputTimingProbe::begin, () -> ends++);
        if (starts != 0 || actions != 0 || ends != 0)
            throw new AssertionError("wrap executed dispatch eagerly");
        normal.run();
        Runnable failed = InputTiming.wrap(() -> { actions++; throw failure; },
            12340, InputTimingProbe::begin, () -> ends++);
        try {
            failed.run();
            throw new AssertionError("exception was swallowed");
        } catch (RuntimeException error) {
            if (error != failure) throw error;
        }
        if (starts != 2 || actions != 2 || ends != 2)
            throw new AssertionError("dispatch boundaries not paired");
        System.out.println("PASS real Java wrapper: deferred dispatch, clock bridge, finally and exception identity");
    }
}
''')
    classes = work / 'java-wrapper'
    run(['javac', '-J-Xmx256m', '-d', str(classes), str(stub), str(timing), str(probe)])
    print(run(['java', '-Xmx128m', '-cp', str(classes),
               'com.ziran.app.InputTimingProbe']), end='')


def main():
    with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR')) as temporary:
        work = Path(temporary)
        queue(work)
        native(work)
        java(work)


if __name__ == '__main__':
    main()
