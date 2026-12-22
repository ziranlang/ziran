#!/usr/bin/env python3
"""Each printed line is out when the call returns, as in Node.

A program that prints and then waits delivers its line to a pipe at once, the
line stays when the program is killed or traps, and console.log keeps its order with
console.error on one stream. JavaScript and Python share the runner's print."""
import os
import select
import signal
import subprocess
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WAIT = {
    'js': 'console.log("first");\nsetTimeout(() => console.log("late"), 5000);\n',
    'py': ('import asyncio\n\n\nasync def main():\n    print("first")\n'
           '    await asyncio.sleep(5)\n    print("late")\n\n\nasyncio.run(main())\n'),
}
TRAP = {
    'js': 'console.log("before", 1);\nconst nothing = Math.random() < 2 ? null : {};\nnothing.x;\n',
    'py': 'print("before", 1)\nnothing = None\nnothing.x\n',
}
ORDER = 'console.log("a");\nconsole.error("b");\nconsole.log("c", 1);\nconsole.error("d");\n'


def build(name, source):
    path = ROOT / f'build/print-flush-{name}'
    path.write_text(source)
    image = path.with_suffix('.zx')
    subprocess.run([ROOT / 'build/ziran-compile', 'build', path, '-o', image], check=True,
                   cwd=ROOT, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)),
                   stdout=subprocess.DEVNULL)
    return image


def first_line(image):
    """The first line through a pipe, and how long it took; then kill -9."""
    started = time.monotonic()
    process = subprocess.Popen([ROOT / 'build/ziran-run', image], stdout=subprocess.PIPE)
    try:
        ready, _, _ = select.select([process.stdout], [], [], 3)
        line = os.read(process.stdout.fileno(), 64) if ready else b''
        return line, time.monotonic() - started
    finally:
        process.send_signal(signal.SIGKILL)
        process.wait()
        process.stdout.close()


def killed(image):
    """Everything a killed program wrote to a file."""
    output = ROOT / 'build/print-flush-killed.txt'
    with output.open('wb') as stream:
        process = subprocess.Popen([ROOT / 'build/ziran-run', image], stdout=stream)
        time.sleep(1.5)
        if process.poll() is not None:
            raise AssertionError(('ended before the kill', image))
        process.send_signal(signal.SIGKILL)
        process.wait()
    return output.read_bytes()


def main():
    for extension, source in WAIT.items():
        image = build(f'wait.{extension}', source)
        line, seconds = first_line(image)
        if line != b'first\n' or seconds >= 1:
            raise AssertionError((extension, 'pipe', line, seconds))
        if killed(image) != b'first\n':
            raise AssertionError((extension, 'killed', killed(image)))
        print(f'PASS .{extension}: first line through a pipe in {seconds:.2f} s, kept on kill')
    for extension, source in TRAP.items():
        trapped = subprocess.run([ROOT / 'build/ziran-run', build(f'trap.{extension}', source)],
                                 stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        if trapped.returncode == 0 or trapped.stdout != b'before 1\n':
            raise AssertionError((extension, 'trap', trapped.returncode, trapped.stdout))
        print(f'PASS .{extension}: the line before a trap is kept')
    image = build('order.js', ORDER)
    both = subprocess.run([ROOT / 'build/ziran-run', image], stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, check=True).stdout
    if both != b'a\nb\nc 1\nd\n':
        raise AssertionError(('order', both))
    print('PASS console.log and console.error keep their order on one stream')


if __name__ == '__main__':
    main()
