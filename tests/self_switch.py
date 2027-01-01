"""SELF=1 or ZIRAN_SELF=1 builds the self-contained tools with Ziran itself. It is off by
default, and other hosts and production builds never use it."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SOURCES = {"ziran-cache": "src/compiler/tools/cache-retain.c",
           "ziran-android-crypto": "src/compiler/tools/android_crypto/main.c",
           "ziran-compile": "src/compiler/driver/main.c"}
SETTINGS = ("CC", "SELF", "ZIRAN_SELF", "ZIRAN_FIRST", "TCC", "ZIRAN_TCC", "ZIRAN_CLANG",
            "PRODUCTION_CC", "MAKEFLAGS", "MFLAGS", "MAKELEVEL")


class SelfSwitch(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory(prefix="ziran-self-test-")
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        self.env = {key: value for key, value in os.environ.items() if key not in SETTINGS}
        self.env.update(HOME=str(self.folder), XDG_CACHE_HOME=str(self.folder / "cache"))

    def tool(self, name, body):
        path = self.folder / name
        path.write_text("#!/bin/sh\n" + body)
        path.chmod(0o755)
        return path

    def command(self, target, *arguments, **env):
        """The line that Make would run to compile TARGET."""
        made = subprocess.run(["make", "-n", "-B", *arguments, f"build/{target}"], cwd=ROOT, text=True,
                              env=dict(self.env, **env), capture_output=True)
        self.assertEqual(made.returncode, 0, made.stderr)
        lines = [line for line in made.stdout.splitlines() if SOURCES[target] in line and " -o " in line]
        self.assertEqual(len(lines), 1, made.stdout[:2000])
        return lines[0]

    def test_is_off_by_default(self):
        self.assertNotIn("ziran-cc.sh", self.command("ziran-cache"))
        for off in ("0", "no", "off", "false", ""):
            self.assertNotIn("ziran-cc.sh", self.command("ziran-cache", f"SELF={off}", ZIRAN_SELF="1"))
        self.assertNotIn("ziran-cc.sh", self.command("ziran-cache", "CC=gcc", ZIRAN_SELF="1"))

    def test_builds_the_three_tools(self):
        for target in SOURCES:
            line = self.command(target, "SELF=1")
            self.assertIn("sh tools/ziran-cc.sh -", line)
        settings = self.folder / ".config/ziran/build.mk"
        settings.parent.mkdir(parents=True)
        settings.write_text("ZIRAN_SELF ?= 1\n")
        self.assertIn("sh tools/ziran-cc.sh -", self.command("ziran-cache"))
        # The settings are no source of the compiler, or no package could be published.
        inputs = subprocess.run(["make", "-s", "CC=cc", "ziran-compiler-inputs"], cwd=ROOT, text=True,
                                env=self.env, capture_output=True)
        self.assertEqual(inputs.returncode, 0, inputs.stderr)
        self.assertNotIn("build.mk", inputs.stdout)

    def test_other_hosts_and_production(self):
        real = shutil.which("uname")
        self.tool("uname", f'[ "$1" = -m ] && echo aarch64 || exec {real} "$@"\n')
        path = f"{self.folder}{os.pathsep}{self.env['PATH']}"
        made = subprocess.run(["make", "-n", "SELF=1", "build/ziran-cache"], cwd=ROOT, text=True,
                              env=dict(self.env, PATH=path), capture_output=True)
        self.assertNotEqual(made.returncode, 0)
        self.assertIn("ziran cc runs only on x86-64 Linux. Build with SELF=0", made.stderr)
        self.assertNotIn("ziran-cc.sh", self.command("ziran-cache", ZIRAN_SELF="0", PATH=path))
        made = subprocess.run(["make", "-n", "production"], cwd=ROOT, text=True, capture_output=True,
                              env=dict(self.env, ZIRAN_SELF="1", ZIRAN_CLANG="my-clang"))
        self.assertNotIn("ziran-cc.sh -", made.stdout)
        self.assertIn("SELF=0", made.stdout)
        self.assertIn(" my-clang -std=gnu11", made.stdout)

    def test_first_compiler(self):
        run = ["sh", "tools/ziran-cc.sh", "-O2", "a file.c"]
        first = self.tool("first", 'echo "$ZIRAN_ROOT"; printf "%s\\n" "$@"; exit 7\n')
        done = subprocess.run(run, cwd=ROOT, env=dict(self.env, ZIRAN_FIRST=str(first)), text=True,
                              capture_output=True)
        self.assertEqual((done.returncode, done.stdout), (7, f"{ROOT}\ncc\n-O2\na file.c\n"))
        # Make gets the C compiler, and the result stays for the next time.
        def sdk(name):
            root = self.folder / name
            (root / "tools").mkdir(parents=True)
            shutil.copy(ROOT / "tools/ziran-cc.sh", root / "tools")
            return root

        root = sdk("sdk")
        self.tool("make", f'for word; do case $word in CC=*) echo "$word" >>{self.folder}/calls ;; esac; done\n'
                          f'cp {first} "$word"\n')
        path = f"{self.folder}{os.pathsep}{self.env['PATH']}"
        for _ in range(2):
            done = subprocess.run(run, cwd=root, env=dict(self.env, PATH=path, CC="my-cc"), text=True,
                                  capture_output=True)
            self.assertEqual((done.returncode, done.stdout), (7, f"{root}\ncc\n-O2\na file.c\n"), done.stderr)
        self.assertEqual((self.folder / "calls").read_text(), "CC=my-cc\n")
        self.assertEqual(sorted(path.name for path in (root / "build/tools/first").iterdir()),
                         ["ziran-compile", "ziran-compile.from"])
        # A failure names the way out and leaves nothing behind.
        self.tool("make", "exit 1\n")
        root = sdk("new")
        done = subprocess.run(run, cwd=root, env=dict(self.env, PATH=path), text=True,
                              capture_output=True)
        self.assertEqual(done.returncode, 1)
        self.assertIn("cannot build the first ziran-compile with cc. Build with SELF=0", done.stderr)
        self.assertEqual(list((root / "build/tools/first").iterdir()), [])


if __name__ == "__main__":
    unittest.main()
