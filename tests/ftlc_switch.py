"""FTLC is opt-in. Without FTLC=1 or ZIRAN_FTLC=1, Make builds the self-contained tools
with CC. A host that cannot run FTLC stops when asked for it. Production uses Clang."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SOURCE = "src/compiler/tools/cache-retain.c"
TARGET = "build/ziran-cache"


class FtlcSwitch(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="ziran-ftlc-test-")
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.bin = self.tmp / "bin"
        self.bin.mkdir()
        self.calls = self.tmp / "calls"
        self.cache = self.tmp / "cache"
        # Anything that would run or fetch FTLC records the call and fails.
        for name in ("ftlc", "curl"):
            self.tool(name, f'echo {name} >> "{self.calls}"\nexit 1\n')
        self.env = {key: value for key, value in os.environ.items()
                    if key not in ("CC", "FTLC", "ZIRAN_FTLC", "TCC", "ZIRAN_TCC", "ZIRAN_CLANG", "PRODUCTION_CC",
                                   "MAKEFLAGS", "MFLAGS", "MAKELEVEL")}
        self.env.update(HOME=str(self.tmp), PATH=f"{self.bin}{os.pathsep}{os.environ['PATH']}",
                        XDG_CACHE_HOME=str(self.cache))

    def tearDown(self):
        self.assertFalse(self.calls.exists(), "FTLC was run or downloaded")
        self.assertFalse((self.cache / "ziran" / "ftlc").exists(), "FTLC cache was created")

    def tool(self, name, body):
        path = self.bin / name
        path.write_text("#!/bin/sh\n" + body)
        path.chmod(0o755)

    def host(self, system, machine, flags=""):
        """Pretend to be another host: uname and the CPU flags in /proc/cpuinfo."""
        uname, grep = shutil.which("uname"), shutil.which("grep")
        self.tool("uname", f'case "$1" in -s) echo {system} ;; -m) echo {machine} ;; '
                           f'*) exec {uname} "$@" ;; esac\n')
        self.tool("grep", 'for argument do\n'
                          '  [ "$argument" = /proc/cpuinfo ] || continue\n'
                          f'  printf "flags\\t\\t: %s\\n" "{flags}"\n  exit 0\ndone\n'
                          f'exec {grep} "$@"\n')

    def make(self, *args, **env):
        return subprocess.run(["make", *args], cwd=ROOT, env=dict(self.env, **env),
                              capture_output=True, text=True)

    def dry_run(self, *args, **env):
        """The compiler line of a forced ziran-cache build."""
        result = self.make("-n", "-W", SOURCE, *args, TARGET, **env)
        self.assertEqual(result.returncode, 0, result.stderr)
        lines = [line for line in result.stdout.splitlines() if SOURCE in line]
        self.assertEqual(len(lines), 1, result.stdout)
        return lines[0].strip()

    def assert_cc(self, line, cc="cc"):
        self.assertTrue(line.startswith(cc + " "), line)
        self.assertNotIn("ftlc", line)

    def assert_ftlc(self, line):
        self.assertTrue(line.startswith("sh tools/ftlc.sh "), line)

    @unittest.skipUnless(os.uname().machine == "x86_64" and Path("/proc/cpuinfo").exists(), "Linux x64 only")
    def test_probe_uses_machine_setting_and_propagates_failure(self):
        flags = Path("/proc/cpuinfo").read_text().split()
        if not {"avx2", "bmi2"}.issubset(flags):
            self.skipTest("FTLC needs AVX2 and BMI2")
        settings = self.tmp / ".config/ziran/build.mk"
        settings.parent.mkdir(parents=True)
        settings.write_text("ZIRAN_FTLC ?= 1\n")
        self.tool("ftlc", 'echo "$@"; exit 23\n')
        result = subprocess.run([ROOT / "tests/standalone-cc", "-O2", "probe.c"],
                                env=self.env, capture_output=True, text=True)
        self.assertEqual(result.returncode, 23, result.stderr)
        self.assertTrue(result.stdout.startswith("-j 1 "), result.stdout)
        self.assertTrue(result.stdout.rstrip().endswith("-O2 probe.c"), result.stdout)

    def test_default_builds_with_cc(self):
        self.host("Linux", "x86_64", "fpu sse4_2 avx avx2 bmi1 bmi2")
        self.assert_cc(self.dry_run())
        self.assert_cc(self.dry_run("CC=gcc"), "gcc")

    def test_switch_turns_ftlc_on(self):
        self.host("Linux", "x86_64", "fpu sse4_2 avx avx2 bmi1 bmi2")
        self.assert_ftlc(self.dry_run("FTLC=1"))
        self.assert_ftlc(self.dry_run(ZIRAN_FTLC="1"))

    def test_off_values_override_the_environment(self):
        self.host("Linux", "x86_64", "fpu sse4_2 avx avx2 bmi1 bmi2")
        for value in ("0", "no", "off", "false", ""):
            self.assert_cc(self.dry_run(f"FTLC={value}", ZIRAN_FTLC="1"))

    def test_a_given_compiler_wins_over_the_setting(self):
        self.host("Linux", "x86_64", "fpu sse4_2 avx avx2 bmi1 bmi2")
        self.assert_cc(self.dry_run("CC=gcc", ZIRAN_FTLC="1"), "gcc")
        self.assert_cc(self.dry_run(CC="gcc", ZIRAN_FTLC="1"), "gcc")
        self.assert_ftlc(self.dry_run("FTLC=1", "CC=gcc"))

    def test_setting_of_this_computer(self):
        self.host("Linux", "x86_64", "fpu sse4_2 avx avx2 bmi1 bmi2")
        settings = self.tmp / ".config/ziran/build.mk"
        settings.parent.mkdir(parents=True)
        settings.write_text("ZIRAN_FTLC ?= 1\n")
        self.assert_ftlc(self.dry_run())
        self.assert_cc(self.dry_run("CC=gcc"), "gcc")
        self.assert_cc(self.dry_run("FTLC=0"))
        self.assert_cc(self.dry_run(ZIRAN_FTLC="0"))
        # The settings are no source of the compiler, or no package could be published.
        inputs = self.make("-s", "CC=cc", "ziran-compiler-inputs")
        self.assertEqual(inputs.returncode, 0, inputs.stderr)
        self.assertNotIn("build.mk", inputs.stdout)

    def test_production_uses_clang_only(self):
        self.host("Linux", "x86_64", "fpu sse4_2 avx avx2 bmi1 bmi2")
        for args, env, cc in (((), {}, "clang"), ((), {"ZIRAN_CLANG": "clang-18"}, "clang-18"),
                              (("FTLC=1", "PRODUCTION_CC=gcc"), {}, "gcc")):
            result = self.make("-n", "production", *args, ZIRAN_FTLC="1", **env)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertNotIn("tools/ftlc.sh -", result.stdout)
            self.assertIn(f" {cc} -std=gnu11", result.stdout)

    def assert_stops(self, reason, *args, **env):
        result = self.make("-n", *args, TARGET, **env)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(f"ftlc: {reason}. Build with FTLC=0", result.stderr)

    def test_hosts_that_cannot_run_ftlc_stop(self):
        self.host("Linux", "x86_64", "fpu sse4_2 avx")
        self.assert_stops("this CPU has no AVX2 and BMI2, which FTLC needs", "FTLC=1")
        self.assert_stops("this CPU has no AVX2 and BMI2, which FTLC needs", ZIRAN_FTLC="1")
        self.assert_cc(self.dry_run())
        self.host("Linux", "x86_64", "fpu avx avx2 bmi1")
        self.assert_stops("this CPU has no BMI2, which FTLC needs", "FTLC=1")
        self.host("Linux", "aarch64", "fp asimd")
        self.assert_stops("FTLC runs only on x86-64 Linux", "FTLC=1")
        self.assert_cc(self.dry_run())

    def test_script_stops_before_running_or_fetching(self):
        self.host("Linux", "x86_64", "fpu sse4_2 avx")
        result = subprocess.run(["sh", "tools/ftlc.sh", "--version"], cwd=ROOT, env=self.env,
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stderr.count("\n"), 1, result.stderr)
        self.assertIn("has no AVX2 and BMI2", result.stderr)


if __name__ == "__main__":
    unittest.main()
