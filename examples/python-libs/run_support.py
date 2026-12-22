"""Bounded execution for example verification, including descendant cleanup."""
import os
import signal
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def execute(command, log, cwd, env, timeout=90):
    with log.open('wb') as output:
        process = subprocess.Popen(command, cwd=cwd, env=env, stdout=output,
                                   stderr=subprocess.STDOUT, start_new_session=True)
        try:
            return process.wait(timeout=timeout)
        except (subprocess.TimeoutExpired, KeyboardInterrupt):
            os.killpg(process.pid, signal.SIGTERM)
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                os.killpg(process.pid, signal.SIGKILL)
                process.wait()
            return 124


def private_dialogs(command):
    """Accept only real Tk dialogs in a new X server. Missing windows fail the run."""
    driver = r'''
    set -eu
    command -v xdotool >/dev/null
    "$@" &
    app=$!
    trap 'kill "$app" 2>/dev/null || true' EXIT
    for title in 'ZX question' 'ZX confirmation'; do
        while kill -0 "$app" 2>/dev/null; do
            window=$(xdotool search --onlyvisible --name "^$title$" | head -1)
            if [ -n "$window" ]; then break; fi
            sleep 0.05
        done
        if [ -z "${window:-}" ]; then echo "Missing dialog: $title"; exit 1; fi
        xdotool windowfocus --sync "$window"
        xdotool key Escape
        window=''
    done
    wait "$app"
    trap - EXIT
    '''
    return [str(ROOT / 'tools/private-display'), 'sh', '-c', driver, 'dialog-check', *command]
