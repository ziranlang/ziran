"""FTLC is opt-in. Without FTLC=1 or ZIRAN_FTLC=1, and on hosts that cannot run it,
Make builds the self-contained tools with CC and never fetches or runs FTLC."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SOURCE = "src/compiler/tools/cache-retain.c"
TARGET = "build/ziran-cache"
FALLBACK = "ftlc:"


def host_runs_ftlc():
    if os.uname().sysname != "Linux" or os.uname().machine != "x86_64":
        return False
    try:
        lines = Path("/proc/cpuinfo").read_text().splitlines()
    except OSError:
        return False
    for line in lines:
        if line.startswith("flags"):
            flags = line.partition(":")[2].split()
            return "avx2" in flags and "bmi2" in flags
    return False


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
                    if key not in ("CC", "FTLC", "ZIRAN_FTLC", "MAKEFLAGS", "MFLAGS", "MAKELEVEL")}
        self.env.update(PATH=f"{self.bin}{os.pathsep}{os.environ['PATH']}",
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

    def dry_run(self, *args, **env):
        """The compiler line of a forced ziran-cache build, and Make's FTLC notes."""
        result = subprocess.run(["make", "-n", "-W", SOURCE, *args, TARGET], cwd=ROOT,
                                env=dict(self.env, **env), capture_output=True, text=True,
                                check=True)
        lines = [line for line in result.stdout.splitlines() if SOURCE in line]
        self.assertEqual(len(lines), 1, result.stdout)
        notes = [line for line in result.stderr.splitlines() if line.startswith(FALLBACK)]
        return lines[0].strip(), notes

    def assert_cc(self, line, cc="cc"):
        self.assertTrue(line.startswith(cc + " "), line)
        self.assertNotIn("ftlc", line)

    def assert_ftlc(self, line):
        self.assertTrue(line.startswith("sh tools/ftlc.sh "), line)

    def test_default_builds_with_cc(self):
        self.host("Linux", "x86_64", "fpu sse4_2 avx avx2 bmi1 bmi2")
        line, notes = self.dry_run()
        self.assert_cc(line)
        self.assertEqual(notes, [])
        line, notes = self.dry_run("CC=gcc")
        self.assert_cc(line, "gcc")

    def test_switch_turns_ftlc_on(self):
        self.host("Linux", "x86_64", "fpu sse4_2 avx avx2 bmi1 bmi2")
        self.assert_ftlc(self.dry_run("FTLC=1")[0])
        self.assert_ftlc(self.dry_run(ZIRAN_FTLC="1")[0])
        self.assert_ftlc(self.dry_run("CC=gcc", ZIRAN_FTLC="1")[0])

    def test_off_values_override_the_environment(self):
        self.host("Linux", "x86_64", "fpu sse4_2 avx avx2 bmi1 bmi2")
        for value in ("0", "no", "off", "false", ""):
            line, notes = self.dry_run(f"FTLC={value}", ZIRAN_FTLC="1")
            self.assert_cc(line)
            self.assertEqual(notes, [])

    def test_cpu_without_avx2_falls_back(self):
        self.host("Linux", "x86_64", "fpu sse4_2 avx")
        for args, env in ((["FTLC=1"], {}), (["CC=gcc"], {"ZIRAN_FTLC": "1"})):
            line, notes = self.dry_run(*args, **env)
            cc = "gcc" if "CC=gcc" in args else "cc"
            self.assert_cc(line, cc)
            self.assertEqual(notes, [f"ftlc: this CPU has no AVX2 and BMI2, which FTLC needs; "
                                     f"building with {cc} instead."])

    def test_cpu_without_bmi2_falls_back(self):
        self.host("Linux", "x86_64", "fpu avx avx2 bmi1")
        line, notes = self.dry_run("FTLC=1")
        self.assert_cc(line)
        self.assertEqual(len(notes), 1)
        self.assertIn("has no BMI2,", notes[0])

    def test_other_systems_fall_back(self):
        self.host("Linux", "aarch64", "fp asimd")
        line, notes = self.dry_run("FTLC=1")
        self.assert_cc(line)
        self.assertEqual(notes, ["ftlc: FTLC runs only on x86-64 Linux; building with cc instead."])

    def test_script_stops_before_running_or_fetching(self):
        self.host("Linux", "x86_64", "fpu sse4_2 avx")
        result = subprocess.run(["sh", "tools/ftlc.sh", "--version"], cwd=ROOT, env=self.env,
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stderr.count("\n"), 1, result.stderr)
        self.assertIn("has no AVX2 and BMI2", result.stderr)

    def test_this_host(self):
        line, notes = self.dry_run("FTLC=1")
        if host_runs_ftlc():
            self.assert_ftlc(line)
            self.assertEqual(notes, [])
        else:
            self.assert_cc(line)
            self.assertEqual(len(notes), 1, notes)


if __name__ == "__main__":
    unittest.main()
