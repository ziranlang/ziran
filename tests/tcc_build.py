"""TCC=1 builds ziran-run and its libraries with TCC, which has no GCC or Clang behind it.
Its programs keep weak names, NaN and thread-local variables, and print the same."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
TCC = ROOT / "tools/tcc.sh"
RUNNER = "build/ziran-run"
# Each line needs something that a plain TCC does not give.
LANGUAGE = r"""
#include <math.h>
#include <stdio.h>
#include <string.h>
__attribute__((weak)) void nobody_defines_this(void);
struct __attribute__((packed)) tight { char a; int b; };
static _Thread_local int local = 4;
int main(void) {
  unsigned long bits;
  double nan = NAN;
  int swapped = 1;
  int last = __atomic_exchange_n(&swapped, 2, __ATOMIC_SEQ_CST);
  memcpy(&bits, &nan, sizeof bits);
  printf("%d %zu %d %lx %d %d %d\n", nobody_defines_this != 0, sizeof(struct tight), local,
         bits, last, swapped, FLT_EVAL_METHOD);
  return 0;
}
"""


class TccBuild(unittest.TestCase):
    def setUp(self):
        self.env = {key: value for key, value in os.environ.items()
                    if key not in ("CC", "SELF", "TCC", "ZIRAN_SELF", "ZIRAN_TCC", "MAKEFLAGS",
                                   "MFLAGS", "MAKELEVEL", "BUILD_DIR")}
        self.env.update(ZIRAN_ROOT=str(ROOT), ZIRAN_HOT_CODE="0")
        scratch = tempfile.TemporaryDirectory(prefix="ziran-tcc-test-")
        self.addCleanup(scratch.cleanup)
        self.tmp = Path(scratch.name)

    def run_ok(self, *args, **env):
        result = subprocess.run(args, cwd=ROOT, env=dict(self.env, **env),
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr[-2000:])
        return result.stdout

    def runner_line(self, *args, **env):
        lines = self.run_ok("make", "-n", "-W", "src/zx/main.c", *args, RUNNER, **env)
        return next(line for line in lines.splitlines() if "compiler/runner" in line)

    def test_switch(self):
        home = self.tmp / "home"
        settings = home / ".config/ziran/build.mk"
        settings.parent.mkdir(parents=True)
        self.env["HOME"] = str(home)
        self.assertNotIn(str(TCC), self.runner_line())
        self.assertIn(str(TCC), self.runner_line("TCC=1"))
        self.assertIn(str(TCC), self.runner_line(ZIRAN_TCC="1"))
        settings.write_text("ZIRAN_TCC ?= 1\n")
        self.assertIn(str(TCC), self.runner_line())
        self.assertIn(" gcc ", self.runner_line("CC=gcc"))
        self.assertNotIn(str(TCC), self.runner_line("TCC=0"))
        self.assertNotIn("tools/tcc.sh", self.run_ok("make", "-n", "production"))

    def test_language(self):
        source = self.tmp / "language.c"
        source.write_text(LANGUAGE)
        self.run_ok(TCC, source, "-o", self.tmp / "language", "-lm")
        self.assertEqual(self.run_ok(self.tmp / "language"), "0 5 4 7ff8000000000000 1 2 0\n")

    def test_dependencies_of_preprocessed_text(self):
        """Build caches preprocess first and read the headers from the same run."""
        source, rule, text = (self.tmp / name for name in ("a.c", "a.d", "a.i"))
        (self.tmp / "own.h").write_text("int own;\n")
        source.write_text('#include "own.h"\n')
        self.run_ok(TCC, "-E", "-CC", "-MD", "-MF", rule, "-MT", "unit", source, "-o", text)
        self.assertIn("int own;", text.read_text())
        self.assertIn(str(self.tmp / "own.h"), rule.read_text())
        self.run_ok(TCC, "-c", "-x", "cpp-output", text, "-o", self.tmp / "a.o")

    def test_runner_and_its_libraries(self):
        """A document loads zx-html.so, and the clipboard has weak names without a window."""
        self.run_ok("make", "-s", "-j4", "TCC=1", f"BUILD_DIR={self.tmp}",
                    *(str(self.tmp / name) for name in
                      ("ziran-run", "zx-modules.so", "zx-html.so", "zx-namespace.so")))
        compiler = os.environ.get("ZIRAN_COMPILER", ROOT / "build/ziran-compile")
        for program, expected in (("async_context_basic", "('one', 'a') ('two', 'b') two\nroot\n"),
                                  ("async_writer_fields", "True [b'data']\nNone True\n")):
            image = self.tmp / "program.zx"
            self.run_ok(compiler, "build", f"tests/coverage/python/programs/{program}.py", "-o", image)
            self.assertTrue(self.run_ok(self.tmp / "ziran-run", image).endswith(expected))


if __name__ == "__main__":
    unittest.main()
