"""Exercise the actual native retention policy with isolated, small budgets."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
import unittest


class Retention(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.build = tempfile.TemporaryDirectory(prefix="ziran-retention-test-")
        cls.binary = Path(cls.build.name) / "retention"
        subprocess.run(["cc", "-std=c99", "-Wall", "-Wextra", "-Werror",
                        "tests/cache_retention.c", "-o", cls.binary], check=True)
        cls.wrapper = Path(cls.build.name) / "ziran-cache"
        subprocess.run(["cc", "-std=c99", "-Wall", "-Wextra", "-Werror",
                        "src/compiler/tools/cache-retain.c", "-o", cls.wrapper], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.build.cleanup()

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="ziran-retention-data-")
        self.addCleanup(self.tmp.cleanup)
        self.home = Path(self.tmp.name)
        self.root = self.home / "ziran"
        self.root.mkdir(mode=0o700)
        self.env = dict(os.environ, XDG_CACHE_HOME=str(self.home),
                        ZIRAN_CACHE_RESERVE_GIB="0")
        self.old = time.time() - 7200

    def data(self, relative, old=True):
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(b"x" * 8192)
        if old:
            os.utime(path, (self.old, self.old))
        return path

    def populate(self):
        return [self.data("objects/" + f"{i:064x}" + ".zo") for i in range(8)]

    def run_policy(self):
        return subprocess.run([self.binary], env=self.env, check=True)

    def hold(self, mode="hold", executable=None):
        proc = subprocess.Popen([executable or self.binary, mode], env=self.env,
                                stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                text=True)
        self.addCleanup(self.stop, proc)
        self.assertEqual(proc.stdout.readline().strip(), "ready")
        return proc

    @staticmethod
    def stop(proc):
        if proc.stdin and not proc.stdin.closed:
            proc.stdin.close()
        proc.wait(timeout=10)
        if proc.stdout:
            proc.stdout.close()

    def test_bound_and_protected_data(self):
        old = self.populate()
        recent = self.data("native/" + "f" * 64 + ".so", old=False)
        preserved = [self.data(name) for name in
                     ("sources/history", "downloads/package", "projects/owner/file",
                      "native/owner-notes", "objects/owner-notes")]
        outside = self.home / "owner-data"
        outside.write_text("keep")
        link = self.root / "objects" / ("e" * 64 + ".zo")
        link.symlink_to(outside)
        hard = self.root / "objects" / ("d" * 64 + ".zo")
        os.link(outside, hard)
        self.run_policy()
        self.assertLessEqual(sum(p.stat().st_blocks * 512 for p in old if p.exists())
                             + recent.stat().st_blocks * 512, 16384)
        self.assertTrue(all(p.exists() for p in preserved))
        self.assertTrue(recent.exists())
        self.assertTrue(link.is_symlink())
        self.assertTrue(hard.exists())
        self.assertEqual(outside.read_text(), "keep")

    def test_concurrent_reader_writer_lease(self):
        holder = self.hold()
        files = self.populate()
        (self.root / ".retention-scan").unlink(missing_ok=True)
        self.data("native/" + "a" * 64 + ".so")
        self.run_policy()
        self.assertTrue(all(p.exists() for p in files))
        self.assertFalse((self.root / ".retention-scan").exists())
        self.stop(holder)
        self.run_policy()
        self.assertFalse(all(p.exists() for p in files))

    def test_inherited_descendant_lease(self):
        holder = self.hold("descendant")
        holder.wait(timeout=10)
        files = self.populate()
        (self.root / ".retention-scan").unlink(missing_ok=True)
        self.run_policy()
        self.assertTrue(all(p.exists() for p in files))
        holder.stdin.close()
        holder.stdout.read()
        self.run_policy()
        self.assertFalse(all(p.exists() for p in files))

    def test_legacy_compiler_defers(self):
        files = self.populate()
        legacy = self.home / "retention-legacy"
        shutil.copyfile(self.binary, legacy)
        legacy.chmod(0o700)
        holder = self.hold("legacy", legacy)
        self.run_policy()
        self.assertTrue(all(p.exists() for p in files))
        self.stop(holder)
        self.run_policy()
        self.assertFalse(all(p.exists() for p in files))

    def test_uninspectable_legacy_compiler_defers(self):
        files = self.populate()
        legacy = self.home / "retention-legacy"
        shutil.copyfile(self.binary, legacy)
        legacy.chmod(0o700)
        holder = self.hold("legacy-private", legacy)
        self.run_policy()
        self.assertTrue(all(p.exists() for p in files))
        self.stop(holder)
        self.run_policy()
        self.assertFalse(all(p.exists() for p in files))

    def test_exec_descendant_survives_wrapper_exit(self):
        script = "import sys; print('ready', flush=True); sys.stdin.read()"
        proc = subprocess.Popen([self.wrapper, sys.executable, "-c", script],
                                env=self.env, stdin=subprocess.PIPE,
                                stdout=subprocess.PIPE, text=True)
        self.addCleanup(self.stop, proc)
        self.assertEqual(proc.stdout.readline().strip(), "ready")
        files = self.populate()
        (self.root / ".retention-scan").unlink(missing_ok=True)
        proc.kill()
        proc.wait(timeout=10)
        self.run_policy()
        self.assertTrue(all(p.exists() for p in files))
        proc.stdin.close()
        proc.stdout.read()
        self.run_policy()
        self.assertFalse(all(p.exists() for p in files))

    def test_project_downloads_and_symlink_directories(self):
        project = "projects/" + "a" * 64
        old = [self.data(project + "/compiler/" + str(i)) for i in range(8)]
        package = self.data(project + "/packages/download")
        source = self.home / "sources"
        source.mkdir()
        (source / "important").write_text("keep")
        (self.root / "frontend").symlink_to(source, target_is_directory=True)
        self.run_policy()
        self.assertFalse(all(p.exists() for p in old))
        self.assertTrue(package.exists())
        self.assertEqual((source / "important").read_text(), "keep")

    def test_frontend_payloads_are_counted(self):
        paths = [self.data("frontend/" + f"{i:064x}" + suffix)
                 for i, suffix in enumerate((".exe", ".zfc", ".zcc", ".meta", ".cmeta"))]
        self.run_policy()
        self.assertLessEqual(sum(p.stat().st_blocks * 512 for p in paths if p.exists()),
                             16384)

    def test_wrapper_exit_and_signal_status(self):
        result = subprocess.run([self.wrapper, "sh", "-c", "exit 23"], env=self.env)
        self.assertEqual(result.returncode, 23)
        result = subprocess.run([self.wrapper, "sh", "-c", "kill -TERM $$"], env=self.env)
        self.assertEqual(result.returncode, 143)

    def test_archive_helper_preserves_stable_outputs(self):
        source = self.home / "main.c"
        output = self.home / "current-program"
        source.write_text("int main(void) { return 0; }\n")
        cache = self.root / "projects" / ("c" * 64) / "compiler"
        env = dict(self.env, BUILD_DIR=str(self.home / "host-build"))
        env.pop("ZIRAN_CACHE_LEASE_FD", None)
        command = [sys.executable, str(Path("tools/compiler-cache.py").resolve()), str(cache),
                   str(output), "cc", "-std=c99", "--", str(source)]
        subprocess.run(command, env=env, cwd=self.home, check=True)
        subprocess.run(command, env=env, cwd=self.home, check=True)
        subprocess.run([output], check=True)
        self.assertTrue((cache / "compiler.a").exists())
        self.assertTrue(source.exists())
        self.assertTrue(output.exists())

    def test_free_space_pressure_and_scan_throttle(self):
        path = self.data("objects/" + "b" * 64 + ".zo")
        self.run_policy()
        self.assertTrue(path.exists())
        self.populate()
        self.run_policy()
        self.assertTrue(path.exists())  # normal scans are throttled
        self.env["ZIRAN_CACHE_RESERVE_GIB"] = "1048576"
        self.run_policy()  # pressure bypasses the interval and low watermark
        self.assertFalse(path.exists())


if __name__ == "__main__":
    unittest.main()
