"""Focused tests for the package image pool and its shared compiler budget."""
import json
import os
from pathlib import Path
import random
import subprocess
import tempfile
import threading
import unittest
from unittest.mock import patch

import all_images


class ImagePoolTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.enterContext(patch.dict(os.environ, ZIRAN_BUILD_JOBS="12", MAKEFLAGS=""))

        # Exercise real nonblocking file locks without competing with SDK builds.
        def isolated_path(path):
            if str(path).startswith("/tmp/ziran-workers-"):
                return self.root / "slots"
            return Path(path)

        self.enterContext(patch.dict(all_images.parallel_jobs.__wrapped__.__globals__,
                                     Path=isolated_path))

    def test_limits(self):
        with patch.dict(all_images.parallel_jobs.__wrapped__.__globals__, worker_limit=lambda: 12):
            self.assertEqual(all_images.image_workers(12), 8)
            self.assertEqual(all_images.image_workers(2), 2)
            self.assertEqual(all_images.image_workers(0), 1)
        os.environ["ZIRAN_BUILD_JOBS"] = "1"
        self.assertEqual(all_images.image_workers(12), 1)
        os.environ["ZIRAN_BUILD_JOBS"] = "0"
        with self.assertRaisesRegex(ValueError, "ZIRAN_BUILD_JOBS"):
            all_images.image_workers(12)

    def test_busy_slots_and_release(self):
        os.environ["MAKEFLAGS"] = "-j3"
        self.assertLessEqual(all_images.image_workers(8), 3)
        self.enterContext(patch.dict(all_images.parallel_jobs.__wrapped__.__globals__,
                                     worker_limit=lambda: 3))
        with all_images.parallel_jobs(3):
            self.assertEqual(all_images.image_workers(8), 1)
        with all_images.parallel_jobs(1):
            self.assertEqual(all_images.image_workers(8), 2)
        with all_images.parallel_jobs(3) as released:
            self.assertEqual(released, 3)

    def test_all_entries_and_link_orders(self):
        folder = self.root / "modules" / "demo"
        folder.mkdir(parents=True)
        entries = {name: {"source": name} for name in "cabde"}
        (folder / "zx-package.json").write_text(json.dumps({"entries": entries}))
        images = [f"demo__{name}.zx" for name in entries]
        built, links = [], {}
        os.environ["ZIRAN_BUILD_JOBS"] = "2"
        self.enterContext(patch.dict(all_images.parallel_jobs.__wrapped__.__globals__,
                                     worker_limit=lambda: 2))
        second = threading.Event()

        def run(args, *, env, **kwargs):
            if args[0] == "node":
                self.assertEqual([path.name for path in args[3:]], images)
                return subprocess.CompletedProcess(args, 0, json.dumps(all_images.WASM_ONLY))
            source = args[2]
            if isinstance(source, Path):
                self.assertIs(env, all_images.ENV)
                links[source.stem] = [line.split('"')[1][2:] for line in
                                      source.read_text().splitlines() if line.startswith("import")]
            else:
                self.assertEqual(env["ZIRAN_BUILD_JOBS"], "1")
                if source == "c":
                    with all_images.parallel_jobs(2) as available:
                        self.assertEqual(available, 2)
                    self.assertTrue(second.wait(5))
                built.append(source)
                if source == "a":
                    second.set()
            return subprocess.CompletedProcess(args, 0)

        with patch.object(all_images, "SDK", self.root), patch.object(subprocess, "run", run), \
                patch("builtins.print"):
            all_images.main()
        self.assertCountEqual(built, entries.keys())
        self.assertEqual(links, {"forwards": images, "backwards": images[::-1],
                                 "shuffled": random.Random(1).sample(images, len(images))})


if __name__ == "__main__":
    unittest.main()
