#!/usr/bin/env python3
"""Offline correlation contract; synthetic stamps are not device measurements."""

from pathlib import Path
import os
import runpy
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
collect = runpy.run_path(
    ROOT / "tests/benchmarks/platform-runners/input_latency.py")["collect"]
BASE = 1_000_000_000_000
MS = 1_000_000

PRODUCER = r'''

#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdint.h>
#include <time.h>
int timing_test_clock(clockid_t clock, struct timespec *time);
#define clock_gettime timing_test_clock
#include "platform/android/input_timing.h"
#undef clock_gettime

#if ZIRAN_ANDROID_INPUT_TIMING
static uint64_t tick = UINT64_C(1000002000000);

int timing_test_clock(clockid_t clock, struct timespec *time) {
  if (clock == CLOCK_THREAD_CPUTIME_ID) {
    static long cpu;
    time->tv_sec = 42;
    time->tv_nsec = cpu;
    cpu += 1250000;
    return 0;
  }
  assert(clock == CLOCK_MONOTONIC);
  time->tv_sec = tick / UINT64_C(1000000000);
  time->tv_nsec = tick % UINT64_C(1000000000);
  tick += UINT64_C(1000000);
  return 0;
}

int __android_log_print(int priority, const char *tag, const char *format, ...) {
  assert(priority == ANDROID_LOG_INFO);
  (void)tag;
  va_list arguments;
  va_start(arguments, format);
  int count = vprintf(format, arguments);
  va_end(arguments);
  putchar('\n');
  return count;
}

int main(void) {
  AndroidInputTiming timing = {0};
  android_input_begin(&timing, 1, 999990, 1000000, UINT64_C(1000000000000),
                      UINT64_C(1000000001000));
  android_input_publish(&timing);
  android_input_end(&timing);
  uint64_t first = android_input_capture(&timing);
  assert(first == 1);
  android_input_submit(first, android_input_now());
  uint64_t start = android_input_now();
  uint64_t end = android_input_now();
  android_input_swap(first, start, end, 1);
  /* The same publication can be captured twice. Their queue identities must
   * stay distinct; dropping the second cannot erase the first success. */
  uint64_t second = android_input_capture(&timing);
  assert(second == 2);
  android_input_submit(second, android_input_now());
  android_input_drop(second, android_input_now());
  uint64_t before = tick;
  android_input_publish(&timing); /* Unrelated update clears event ownership. */
  assert(android_input_capture(&timing) == 0);
  android_input_submit(0, 0);
  android_input_drop(0, 0);
  assert(before == tick);
  return 0;
}
#else
static int effects;

static int effect(void) {
  return ++effects;
}

int main(void) {
  android_input_begin(effect(), effect(), effect(), effect(), effect(), effect());
  android_input_publish(effect());
  android_input_end(effect());
  int frame = android_input_capture(effect());
  android_input_submit(effect(), effect());
  android_input_drop(effect(), effect());
  android_input_swap(effect(), effect(), effect(), effect());
  /* Mention effect's address without calling it so -Werror also proves no
   * timing macro evaluated an argument in this ordinary build. */
  (void)&effect;
  assert(frame == 0 && effects == 0);
  puts("disabled");
  return 0;
}
#endif
'''


def record(kind, *fields):
    return "ZX_INPUT\t1\t" + kind + "\t" + "\t".join(map(str, fields)) + "\n"


def sample(event=1, scene=11, base=BASE, uptime=1_000_000):
    return [record("input", event, uptime - 10, uptime, base, base + 1000),
            record("dispatch", event, base + 2 * MS, base + 10 * MS),
            record("scene", scene, event, base + 4 * MS),
            record("submit", scene, base + 12 * MS),
            record("swap", scene, base + 15 * MS, base + 20 * MS, 1)]


class Correlation(unittest.TestCase):
    def test_exact_join_and_stage_costs(self):
        report = collect(sample())
        event = report["events"][0]
        self.assertEqual(event["outcome"], "presented")
        self.assertEqual(event["first_presented_scene"], 11)
        self.assertEqual(event["receive_to_dispatch_ms"], 1.999)
        self.assertEqual(event["dispatch_ms"], 8)
        scene = event["scenes"][0]
        self.assertEqual(scene["dispatch_to_submit_ms"], 2)
        self.assertEqual(scene["submit_to_swap_start_ms"], 3)
        self.assertEqual(scene["swap_ms"], 5)
        self.assertEqual(scene["receive_to_swap_ms"], 19.999)
        self.assertEqual(scene["input_to_swap_bounds_ms"], [28.999, 31])

    def test_cross_thread_log_order_does_not_change_join(self):
        lines = sample() + sample(2, 12, BASE + 30 * MS, 1_000_030)
        self.assertEqual(collect(lines), collect(reversed(lines)))

    def test_no_nearest_frame_substitution(self):
        first = sample()[:-1]
        second = sample(2, 12, BASE + 30 * MS, 1_000_030)
        events = collect(first + second)["events"]
        self.assertEqual(events[0]["outcome"], "not_presented")
        self.assertNotIn("input_to_swap_bounds_ms", events[0])
        self.assertEqual(events[1]["first_presented_scene"], 12)

    def test_queue_supersession_is_not_a_sample(self):
        lines = sample()[:-1] + [record("drop", 11, BASE + 14 * MS)]
        event = collect(lines)["events"][0]
        self.assertEqual(event["outcome"], "not_presented")
        self.assertEqual(event["scenes"][0]["outcome"], "superseded")
        self.assertNotIn("input_to_swap_bounds_ms", event)

    def test_failed_swap_does_not_establish_presentation(self):
        lines = sample()[:-1] + [record("swap", 11, BASE + 15 * MS,
                                       BASE + 20 * MS, -1)]
        event = collect(lines)["events"][0]
        self.assertEqual(event["scenes"][0]["outcome"], "swap_failed")
        self.assertNotIn("input_to_swap_bounds_ms", event)

    def test_repeated_swap_uses_first_success(self):
        lines = sample() + [record("swap", 11, BASE + 25 * MS,
                                   BASE + 30 * MS, 1)]
        event = collect(lines)["events"][0]
        self.assertEqual(event["input_to_swap_bounds_ms"], [28.999, 31])
        self.assertEqual(len(event["scenes"][0]["swap_attempts"]), 2)

    def test_dispatch_only_and_interrupted_dispatch_remain_explicit(self):
        event = collect(sample()[:2])["events"][0]
        self.assertEqual(event["outcome"], "dispatch_only")
        event = collect(sample()[:1])["events"][0]
        self.assertEqual(event["outcome"], "incomplete_dispatch")

    def test_unsubmitted_publication_remains_explicit(self):
        event = collect(sample()[:3])["events"][0]
        self.assertEqual(event["scenes"][0]["outcome"], "unsubmitted")

    def test_preempted_clock_bridge_widens_latency_bounds(self):
        lines = sample()
        lines[0] = record("input", 1, 999_990, 1_000_000,
                          BASE - 2 * MS, BASE + 1000)
        event = collect(lines)["events"][0]
        self.assertEqual(event["input_to_swap_bounds_ms"], [28.999, 33])

    def test_unrelated_log_lines_are_not_retained(self):
        report = collect(["unrelated content\n"] + sample())
        self.assertEqual(report["record_count"], 5)
        self.assertNotIn("unrelated content", str(report))

    def test_orphan_and_missing_identity_fail_closed(self):
        for removed in (0, 1, 2, 3):
            with self.subTest(removed=removed):
                lines = sample()
                del lines[removed]
                with self.assertRaises(ValueError):
                    collect(lines)

    def test_bad_order_duplicate_and_bad_schema_fail_closed(self):
        bad = [
            sample() + [sample()[0]],
            sample() + [record("drop", 11, BASE + 21 * MS)],
            [record("input", 1, 1_000_001, 1_000_000, BASE, BASE + 1000)],
            [record("input", 1, 999_990, 1_000_000, BASE + 1000, BASE)],
            sample()[:1] + [record("dispatch", 1, BASE - MS, BASE)],
            sample()[:2] + [record("scene", 11, 1, BASE + 11 * MS)],
            sample()[:3] + [record("submit", 11, BASE + 9 * MS)],
            sample()[:4] + [record("swap", 11, BASE + 11 * MS, BASE + 20 * MS, 1)],
            sample()[:4] + [record("swap", 11, BASE + 21 * MS, BASE + 20 * MS, 1)],
            sample()[:4] + [record("swap", 11, BASE + 15 * MS, BASE + 20 * MS, 0)],
            ["ZX_INPUT\t2\tinput\t1\t0\t0\t1\t1\n"],
            ["ZX_INPUT\t1\tunknown\t1\n"],
            ["ZX_INPUT\t1\tinput\t1\t0\t0\t1\n"],
            [record("input", 1, 0, 0, 1, 2**63)],
            [record("input", 0, 0, 0, 1, 1)],
            ["ZX_INPUT\t1\tinput\t1\t0\t0\t1\tprivate-content\n"],
        ]
        for index, lines in enumerate(bad):
            with self.subTest(index=index), self.assertRaises(ValueError):
                collect(lines)

    def test_cpu_duration_is_optional_and_bound_to_the_dispatch(self):
        self.assertNotIn("dispatch_cpu_ms", collect(sample())["events"][0])
        cpu = record("cpu", 1, 0)
        self.assertEqual(collect([cpu] + sample())["events"][0]["dispatch_cpu_ms"], 0)
        for bad in ([record("cpu", 2, MS)], [record("cpu", 1, -1)], [cpu, cpu]):
            with self.assertRaises(ValueError):
                collect(sample() + bad)

    def test_normal_build_log_has_no_fake_samples(self):
        with self.assertRaisesRegex(ValueError, "normal APK emits none"):
            collect(["ZX_FRAME\t1\t2\t1\n"])

    def test_record_budget_is_enforced(self):
        with self.assertRaisesRegex(ValueError, "limit exceeded"):
            collect(sample(), max_records=4)


class NativeProducer(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temporary = tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR"))
        cls.addClassCleanup(cls.temporary.cleanup)
        cls.work = Path(cls.temporary.name)
        (cls.work / "android").mkdir()
        (cls.work / "android/log.h").write_text(
            '#define ANDROID_LOG_INFO 4\n'
            'int __android_log_print(int, const char *, const char *, ...);\n')
        source = cls.work / "producer.c"
        source.write_text(PRODUCER)
        for flag in (0, 1):
            executable = cls.work / str(flag)
            subprocess.run([
                # The disabled build needs a system symbol table for nm -u.
                "tests/standalone-cc" if flag else "cc", "-std=c99", "-D_GNU_SOURCE", "-O2", "-Wall", "-Wextra",
                "-Werror", "-Isrc", "-I" + str(cls.work),
                "-DZIRAN_ANDROID_INPUT_TIMING=" + str(flag), str(source),
                "-o", str(executable),
            ], cwd=ROOT, check=True, timeout=30)

    def test_actual_native_helper_records_correlate(self):
        output = subprocess.check_output([self.work / "1"], text=True, timeout=10)
        report = collect(output.splitlines(True))
        event = report["events"][0]
        self.assertEqual(event["first_presented_scene"], 1)
        self.assertEqual(event["scenes"][0]["outcome"], "presented")
        self.assertEqual(event["scenes"][1]["outcome"], "superseded")
        self.assertEqual(event["input_to_swap_bounds_ms"], [15.999, 18])
        self.assertEqual(event["dispatch_cpu_ms"], 1.25)
        self.assertEqual(event["dispatch_ms"], 2)

    def test_disabled_helper_has_no_clock_log_or_argument_work(self):
        output = subprocess.check_output([self.work / "0"], text=True, timeout=10)
        self.assertEqual(output, "disabled\n")
        symbols = subprocess.check_output(["nm", "-u", self.work / "0"], text=True)
        self.assertNotIn("clock_gettime", symbols)
        self.assertNotIn("timing_test_clock", symbols)
        self.assertNotIn("__android_log_print", symbols)


if __name__ == "__main__":
    unittest.main()
