#!/usr/bin/env python3
"""Checks that a sleeping window wakes for another process's change, and only then.

Usage: storage_changes.py PROGRAM, with PROGRAM built from storage_changes.tsx. Needs Xvfb.
"""
import os
import pathlib
import subprocess
import sys
import tempfile
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
PRIVATE = ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS")


def main():
    program = os.path.abspath(sys.argv[1])
    with tempfile.TemporaryDirectory() as data:
        env = {k: v for k, v in os.environ.items() if k not in PRIVATE}
        env["XDG_DATA_HOME"] = data
        env["HARMONY_DESKTOP_RECOVERY"] = "0"
        log = pathlib.Path(data, "log")
        with log.open("w") as out:
            run = subprocess.Popen(
                [ROOT / "tools/private-display", "stdbuf", "-oL", program],
                env=env, stdout=out, stderr=out, start_new_session=True)
        folder = pathlib.Path(data, "ziran", "changes-test")

        def lines(word):
            return [x for x in log.read_text().splitlines() if x.startswith(word)]

        def wait(done, what):
            end = time.monotonic() + 20
            while not done():
                assert run.poll() is None and time.monotonic() < end, (
                    what + "\n" + log.read_text())
                time.sleep(0.01)

        def change(text):
            begin = time.monotonic()
            temporary = folder / "note.new"
            temporary.write_text(text)
            temporary.rename(folder / "note")
            wait(lambda: any(x.endswith("text " + text) for x in lines("count")), text)
            return time.monotonic() - begin

        try:
            wait(lambda: lines("count"), "the program did not start")
            time.sleep(1)
            idle = len(lines("frame"))
            time.sleep(3)
            assert len(lines("frame")) == idle, "frames ran without a change"
            for text in ("first", "second", "third"):
                assert change(text) < 1, "a change took a second"
                time.sleep(0.3)
            settled = len(lines("frame"))
            time.sleep(2)
            assert len(lines("frame")) == settled, "the loop kept running"
            for item in folder.iterdir():
                item.unlink()
            folder.rmdir()
            time.sleep(0.5)
            assert folder.is_dir(), "a removed folder is watched again"
            change("again")
            print("storage changes: ok,", settled - idle, "frames for 3 changes")
        finally:
            if run.poll() is None:
                os.killpg(run.pid, 15)
                run.wait()


main()
