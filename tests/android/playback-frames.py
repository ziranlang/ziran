#!/usr/bin/env python3
"""Test the production hidden-playback scheduler without Android or a device."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CASES = (
    "steady", "ended", "detached", "restored", "restarted", "inflight",
    "timestamp", "deadline", "sleep-wake", "preempt", "wake-inflight",
    "stale-completion", "stale-handler", "end-during-frame",
)
with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
    subprocess.run([
        "javac", "-d", directory,
        str(ROOT / "android/java/com/ziran/app/ZxPlaybackFrames.java"),
        str(ROOT / "tests/android/PlaybackFramesTest.java"),
    ], check=True, timeout=30)
    subprocess.run([
        "java", "-Xmx64m", "-cp", directory,
        "com.ziran.app.PlaybackFramesTest", *CASES,
    ], check=True, timeout=10)
