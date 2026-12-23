"""tools/private-display leaves nothing behind, however the command, the display or itself ends."""

import os
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DISPLAY = str(ROOT / 'tools/private-display')
REPORT = 'echo "$DISPLAY $XAUTHORITY $$"; '


def alive(pid):
    try:
        return Path(f'/proc/{pid}/stat').read_text().rsplit(')', 1)[1].split()[0] != 'Z'
    except OSError:
        return False


def gone(name, pids, number):
    lock = Path(f'/tmp/.X{number}-lock')
    end = time.monotonic() + 15
    while time.monotonic() < end:
        if not any(map(alive, pids)) and not lock.exists():
            return
        time.sleep(0.05)
    raise AssertionError(f'{name}: left {[p for p in pids if alive(p)]}, lock {lock.exists()}')


def started(script, **options):
    helper = subprocess.Popen(
        [DISPLAY, '-s', '-screen 0 320x240x24', 'sh', '-c', REPORT + script],
        stdout=subprocess.PIPE,
        text=True,
        **options,
    )
    display, authority, shell = helper.stdout.readline().split()
    number = int(display[1:])
    server = int(Path(f'/tmp/.X{number}-lock').read_text())
    assert alive(server) and Path(authority).exists() and number >= 99
    return helper, number, [server, int(shell)], Path(authority).parent


def main():
    # The server goes on when its last client leaves: a connection made meanwhile would fail.
    script = 'xprop -root -f KEPT 8s -set KEPT yes; xprop -root KEPT'
    done = subprocess.run([DISPLAY, 'sh', '-c', script], capture_output=True, text=True, timeout=60)
    assert '"yes"' in done.stdout, done

    # The command gets its display, and its status comes back.
    done = subprocess.run(
        [DISPLAY, '-s', '-screen 0 320x240x24', 'sh', '-c', 'xdpyinfo; exit 7'],
        stdout=subprocess.PIPE,
        text=True,
    )
    assert done.returncode == 7 and '320x240 pixels' in done.stdout, done
    assert subprocess.run([DISPLAY, 'sh', '-c', 'kill -9 $$']).returncode == 137

    # Displays next to each other, one ended by its command.
    both = [started('read line', stdin=subprocess.PIPE) for _ in range(2)]
    assert both[0][1] != both[1][1]
    for helper, number, pids, folder in both:
        helper.communicate('\n')
        gone('command ended', pids, number)
        assert not folder.exists()

    # A time limit, also for a command that ignores it.
    for script in ('exec sleep 100', 'trap "" TERM; while :; do sleep 0.1; done'):
        helper, number, pids, folder = started(script)
        helper.terminate()
        assert helper.wait(30) == 128 + signal.SIGTERM
        gone('time limit', pids, number)
        assert not folder.exists()

    # subprocess.run(timeout=…) kills the helper, which can't do anything itself then.
    helper, number, pids, _ = started('exec sleep 100')
    helper.kill()
    gone('killed', pids, number)

    # A server that only ends at the third signal.
    with tempfile.TemporaryDirectory(prefix='private-display-') as folder:
        server = Path(folder, 'Xvfb')
        server.write_text(f'''#!{sys.executable}
import os, signal, sys
lock = '/tmp/.X' + sys.argv[1][1:] + '-lock'
open(lock, 'w').write(str(os.getpid()))
signal.pthread_sigmask(signal.SIG_BLOCK, [signal.SIGTERM])
os.kill(os.getppid(), signal.SIGUSR1)
for _ in range(3):
    signal.sigwait([signal.SIGTERM])
os.unlink(lock)
''')
        server.chmod(0o755)
        environment = dict(os.environ, PATH=f'{folder}:{os.environ["PATH"]}')
        helper, number, pids, _ = started('exit 0', env=environment)
        assert helper.wait(30) == 0
        gone('slow server', pids, number)
        server.write_text('#!/bin/sh\necho "no such option" >&2\nexit 1\n')
        failed = subprocess.run(
            [DISPLAY, 'true'], env=environment, stderr=subprocess.PIPE, text=True
        )
        assert failed.returncode == 1 and 'no such option' in failed.stderr, failed
    print('PASS private displays end with their command')


if __name__ == '__main__':
    main()
