"""Exercise the actual native retention policy with isolated, small budgets."""
import fcntl
import os
import select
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
        cls.addClassCleanup(cls.build.cleanup)
        cc = ["tests/standalone-cc"]
        cls.binary = Path(cls.build.name) / "retention"
        subprocess.run([*cc, "-std=c99", "-Wall", "-Wextra", "-Werror",
                        "tests/cache_retention.c", "-o", cls.binary], check=True)
        cls.wrapper = Path(cls.build.name) / "ziran-cache"
        subprocess.run([*cc, "-std=c99", "-Wall", "-Wextra", "-Werror",
                        "src/compiler/tools/cache-retain.c", "-o", cls.wrapper], check=True)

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

    def drain_policy(self):
        for _ in range(100):
            self.run_policy()
            if not (self.root / ".retention-state").exists():
                return
        self.fail("automatic maintenance did not finish its saved cursor")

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

    def test_interrupted_machine_code(self):
        name = "a" * 64 + ".code"
        stage = "native/." + name + "."
        native = self.root / "native"
        native.mkdir()
        write = """import os, sys, time
with open(sys.argv[1] + str(os.getpid()), 'xb') as output:
    output.write(b'partial')
    output.flush()
    print('ready', flush=True)
    time.sleep(60)
"""
        with subprocess.Popen([sys.executable, "-c", write, self.root / stage],
                              stdout=subprocess.PIPE) as writer:
            try:
                self.assertEqual(writer.stdout.readline(), b"ready\n")
                partial = self.root / (stage + str(writer.pid))
            finally:
                writer.kill()
        protected = [self.data(stage + str(os.getpid())), self.data(stage + "notes"),
                     self.data("native/" + name, old=False)]
        link = self.root / ("native/." + "b" * 64 + ".code." + str(writer.pid))
        link.symlink_to(protected[-1])
        other = self.data("objects/." + name + "." + str(writer.pid))
        directory = os.open(native, os.O_RDONLY | os.O_DIRECTORY)
        try:
            fcntl.flock(directory, fcntl.LOCK_SH)
            subprocess.run([self.wrapper], env=self.env, check=True, capture_output=True)
            self.assertTrue(partial.exists())
        finally:
            os.close(directory)
        subprocess.run([self.wrapper], env=self.env, check=True, capture_output=True)
        self.assertTrue(link.is_symlink() and other.exists())
        self.assertFalse(partial.exists())
        self.assertTrue(all(path.exists() for path in protected))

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
        self.drain_policy()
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

    def objects(self, folder="native", suffix=".o", lock="{}.lock", count=3):
        """Cached native objects as a build leaves them, each with its lock."""
        base = "projects/" + "b" * 64 + "/compiler/" + folder + "/"
        files = []
        for i in range(count):
            path = self.data(base + f"{i:064x}" + suffix)
            (path.parent / lock.format(path.stem)).touch(mode=0o600)
            files.append(path)
        return files

    @unittest.skipUnless(sys.platform == "linux", "needs recorded reads")
    def test_unused_objects_are_trimmed_while_builds_run(self):
        self.hold()
        compiler = "projects/" + "b" * 64 + "/compiler/"
        files = [*self.objects(), *self.objects("native/llvm"),
                 *self.objects("native/llvm", ".bc"), *self.objects("native", ".sha256"),
                 *self.objects("android", ".o", "{}.o.lock")]
        links = [self.data(compiler + "native/llvm/thinlto-" + "c" * 64 + "/llvmcache-" + str(i))
                 for i in range(3)]
        unproven = [self.data(compiler + name) for name in
                    ("compiler.a", "native/" + "d" * 64 + ".o", "native/" + "0" * 64 + ".h")]
        self.env["ZIRAN_CACHE_RESERVE_GIB"] = "1048576"
        (self.root / ".retention-scan").unlink(missing_ok=True)
        self.drain_policy()
        self.assertTrue(all(p.exists() for p in files), "a link may still use new objects")
        self.assertFalse(any(p.exists() for p in links))
        self.env["RETENTION_HOURS_LATER"] = "3"
        self.drain_policy()
        self.assertFalse(any(p.exists() for p in files))
        self.assertTrue(all(p.exists() for p in unproven))
        self.assertFalse((self.root / ".retention-scan").exists())

    @unittest.skipUnless(sys.platform == "linux", "needs recorded reads")
    def test_objects_that_a_build_read_survive(self):
        self.hold()
        read, locked, unused = self.objects()
        self.env["ZIRAN_CACHE_RESERVE_GIB"] = "1048576"
        self.env["RETENTION_HOURS_LATER"] = "3"
        with open(locked.with_suffix(".lock")) as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            for _ in range(2):
                # Later reads within a day don't move the access time again with
                # relatime, so every scan has to ask for a new one.
                time.sleep(0.02)
                read.read_bytes()
                self.assertGreater(read.stat().st_atime_ns, read.stat().st_ctime_ns)
                subprocess.run([self.binary, "once"], env=self.env, check=True)
                self.assertTrue(read.exists())
                self.assertLessEqual(read.stat().st_atime_ns, read.stat().st_ctime_ns)
            self.assertTrue(locked.exists())
            self.assertFalse(unused.exists())
        self.drain_policy()
        self.assertFalse(read.exists())
        self.assertFalse(locked.exists())

    @unittest.skipUnless(sys.platform == "linux", "needs recorded reads")
    def test_objects_wait_for_the_lease_without_access_times(self):
        holder = self.hold()
        files = self.objects(count=8)
        self.env.update(RETENTION_NOATIME="1", RETENTION_HOURS_LATER="3")
        self.run_policy()
        self.assertTrue(all(p.exists() for p in files))
        self.stop(holder)
        self.run_policy()
        self.assertFalse(all(p.exists() for p in files))

    def test_reader_can_enter_during_slow_count(self):
        files = self.populate()
        scanner = subprocess.Popen(
            [self.binary, "pause-scan", self.root / "objects"],
            env=self.env, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        self.addCleanup(self.stop, scanner)
        self.assertTrue(select.select([scanner.stdout], [], [], 5)[0])
        self.assertEqual(scanner.stdout.readline().strip(), "ready")
        reader = subprocess.Popen([self.binary, "hold"], env=self.env,
                                  stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  text=True)
        self.addCleanup(self.stop, reader)
        try:
            self.assertTrue(select.select([reader.stdout], [], [], 2)[0],
                            "cache reader blocked behind read-only retention count")
            self.assertEqual(reader.stdout.readline().strip(), "ready")
        finally:
            self.stop(scanner)
        self.assertTrue(all(p.exists() for p in files),
                        "maintenance deleted files while reader held its lease")
        self.assertFalse((self.root / ".retention-scan").exists())
        self.stop(reader)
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

    def paused_deletion(self):
        lease = self.root / ".retention.lock"
        lease.touch(mode=0o600)
        scanner = subprocess.Popen([self.binary, "pause-delete", lease],
                                   env=self.env, stdin=subprocess.PIPE,
                                   stdout=subprocess.PIPE, text=True)
        self.addCleanup(self.stop, scanner)
        self.assertTrue(select.select([scanner.stdout], [], [], 5)[0])
        self.assertEqual(scanner.stdout.readline().strip(), "ready")
        return scanner

    def test_batch_lease_and_low_water_mark(self):
        lease = self.root / ".retention.lock"
        lease.touch(mode=0o600)
        files = [self.data(f"objects/{i:064x}.zo") for i in range(36)]
        if any(p.stat().st_blocks != 16 for p in files):
            self.skipTest("fixture requires 8 KiB allocations")
        count = subprocess.check_output([self.binary, "leases", lease], env=self.env,
                                        text=True, timeout=10)
        # Two full groups and two more removals. Stop halfway through the last
        # group when the remaining two files reach the 16 KiB low-water mark.
        self.assertEqual(int(count), 3)
        self.assertEqual(sum(p.exists() for p in files), 2)

    def test_deletion_revalidates_recent_writes(self):
        files = self.populate()
        scanner = self.paused_deletion()
        reader = self.hold()
        for path in files:
            path.write_bytes(b"updated")
            os.utime(path, None)
        self.stop(reader)
        self.stop(scanner)
        self.assertTrue(all(p.read_bytes() == b"updated" for p in files))

    def test_deletion_revalidates_replaced_candidates(self):
        files = self.populate()
        scanner = self.paused_deletion()
        reader = self.hold()
        target = self.home / "owner-file"
        target.write_text("preserve")
        for path in files:
            path.unlink()
            path.symlink_to(target)
        self.stop(reader)
        self.stop(scanner)
        self.assertTrue(all(p.is_symlink() for p in files))
        self.assertEqual(target.read_text(), "preserve")

    def test_automatic_cursor_survives_interruption(self):
        for i in range(180):
            self.data("projects/" + f"{i:064x}" + "/build/data")
        self.env["ZIRAN_CACHE_RESERVE_GIB"] = "1048576"
        subprocess.run([self.binary, "once"], env=self.env, check=True)
        state = self.root / ".retention-state"
        self.assertTrue(state.exists())
        saved = state.read_bytes()
        scanner = subprocess.Popen(
            [self.binary, "pause-scan", self.root / "projects"],
            env=self.env, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        self.addCleanup(self.stop, scanner)
        self.assertTrue(select.select([scanner.stdout], [], [], 5)[0])
        self.assertEqual(scanner.stdout.readline().strip(), "ready")
        started = time.monotonic()
        subprocess.run([self.binary, "once"], env=self.env, timeout=2, check=True)
        self.assertLess(time.monotonic() - started, 2)
        self.assertEqual(state.read_bytes(), saved)
        scanner.kill()
        scanner.wait(timeout=5)
        self.assertEqual(state.read_bytes(), saved)
        self.drain_policy()
        self.assertFalse(state.exists())
        self.assertTrue((self.root / ".retention-scan").exists())
        self.assertFalse(list((self.root / "projects").glob("*/build/data")))

    def test_corrupt_or_symlink_cursor_is_not_trusted(self):
        for symlink in (False, True):
            with self.subTest(symlink=symlink):
                files = self.populate()
                state = self.root / ".retention-state"
                state.unlink(missing_ok=True)
                target = self.home / "owner-state"
                target.write_text("preserve")
                if symlink:
                    state.symlink_to(target)
                else:
                    state.write_bytes(b"interrupted checkpoint")
                subprocess.run([self.binary, "maintain"], env=self.env,
                               timeout=10, check=True)
                self.assertFalse(all(p.exists() for p in files))
                self.assertEqual(target.read_text(), "preserve")

    def test_explicit_maintenance_drains_automatic_cursor(self):
        for i in range(180):
            self.data("projects/" + f"{i:064x}" + "/compiler/data")
        subprocess.run([self.binary, "once"], env=self.env, check=True)
        self.assertTrue((self.root / ".retention-state").exists())
        subprocess.run([self.binary, "maintain"], env=self.env,
                       timeout=10, check=True)
        self.assertFalse((self.root / ".retention-state").exists())
        self.assertTrue((self.root / ".retention-scan").exists())

    def test_checkpoint_does_not_unlink_hardlinked_metadata(self):
        self.populate()
        target = self.home / "owner-state"
        target.write_text("preserve")
        state = self.root / ".retention-state"
        os.link(target, state)
        subprocess.run([self.binary, "maintain"], env=self.env,
                       timeout=10, check=True)
        self.assertTrue(state.exists())
        self.assertEqual(state.stat().st_ino, target.stat().st_ino)
        self.assertEqual(target.read_text(), "preserve")

    def test_counting_pauses_between_slices(self):
        for i in range(600):
            self.data("projects/" + f"{i:064x}" + "/compiler/data")
        state = self.root / ".retention-state"
        self.env["RETENTION_PAUSE"] = "1"
        self.run_policy()
        first = state.read_bytes()
        self.run_policy()
        self.assertEqual(state.read_bytes(), first)
        os.utime(state, (self.old, self.old))
        self.run_policy()
        self.assertTrue(not state.exists() or state.read_bytes() != first)

    def test_read_error_keeps_cursor_pending(self):
        self.populate()
        subprocess.run([self.binary, "fail-once", self.root / "objects"],
                       env=self.env, check=True)
        self.assertTrue((self.root / ".retention-state").exists())
        self.assertFalse((self.root / ".retention-scan").exists())
        self.drain_policy()
        self.assertFalse((self.root / ".retention-state").exists())
        self.assertTrue((self.root / ".retention-scan").exists())

    def test_replaced_cursor_directory_does_not_escape_cache(self):
        for i in range(600):
            self.data("frontend/" + f"{i:064x}" + ".meta")
        subprocess.run([self.binary, "once"], env=self.env, check=True)
        self.assertTrue((self.root / ".retention-state").exists())
        moved = self.home / "moved-frontend"
        (self.root / "frontend").rename(moved)
        (self.root / "frontend").symlink_to(moved, target_is_directory=True)
        subprocess.run([self.binary, "maintain"], env=self.env,
                       timeout=10, check=True)
        self.assertEqual(len(list(moved.iterdir())), 600)
        self.assertTrue((self.root / "frontend").is_symlink())
        self.assertFalse((self.root / ".retention-state").exists())

    def test_writer_touched_empty_directory_survives_pruning(self):
        relative = "projects/" + "a" * 64 + "/build/staging"
        files = [self.data(relative + "/" + str(i)) for i in range(8)]
        directory = self.root / relative
        os.utime(directory, (self.old, self.old))
        self.env["ZIRAN_CACHE_RESERVE_GIB"] = "1048576"
        scanner = self.paused_deletion()
        reader = self.hold()
        active = directory / "active"
        active.mkdir()
        active.rmdir()
        self.stop(reader)
        self.stop(scanner)
        self.assertTrue(directory.is_dir())
        self.assertFalse(any(p.exists() for p in files))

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

    def test_recent_empty_build_directories_survive_pressure(self):
        # An Android build creates its assets folder, runs the compiler, and
        # only then copies the image into it.
        build = self.root / "projects" / ("e" * 64) / "build"
        assets = build / "android-active" / "assets"
        assets.mkdir(parents=True)
        old = [self.data("projects/" + "e" * 64 + "/build/android-active/" + str(i))
               for i in range(8)]
        stale = build / "android-stale" / "assets"
        stale.mkdir(parents=True)
        for path in (stale, stale.parent):
            os.utime(path, (self.old, self.old))
        self.env["ZIRAN_CACHE_RESERVE_GIB"] = "1048576"
        self.drain_policy()
        self.assertTrue(assets.is_dir())
        self.assertFalse(stale.parent.exists())
        self.assertFalse(all(p.exists() for p in old))

    def test_frontend_payloads_are_counted(self):
        paths = [self.data("frontend/" + f"{i:064x}" + suffix)
                 for i, suffix in enumerate((".exe", ".zfc", ".zcc", ".meta", ".cmeta"))]
        self.run_policy()
        self.assertLessEqual(sum(p.stat().st_blocks * 512 for p in paths if p.exists()),
                             16384)

    @unittest.skipUnless(sys.platform == "linux", "needs recorded reads")
    def test_wrapper_reports_its_own_pass(self):
        self.hold()
        self.data("projects/" + "b" * 64 + "/compiler/compiler.a")
        self.data("projects/" + "b" * 64 + "/compiler/native/llvm/thinlto-0/llvmcache-0")
        (self.root / ".retention-scan").unlink(missing_ok=True)
        self.env["ZIRAN_CACHE_RESERVE_GIB"] = "1048576"
        result = subprocess.run([self.wrapper], env=self.env, check=True,
                                stdout=subprocess.PIPE, text=True)
        self.assertEqual(result.stdout, "ziran cache: deferred: active cache lease; "
                                        "before=16384 after=8192 bytes\n")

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
        self.drain_policy()
        self.assertFalse(path.exists())


if __name__ == "__main__":
    unittest.main()
