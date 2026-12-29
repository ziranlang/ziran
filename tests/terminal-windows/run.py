#!/usr/bin/env python3
"""Move running sessions and messages between separate Terminal processes."""
import os
from pathlib import Path
import signal
import socket
import subprocess as sp
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]


def start(role, group):
    return sp.Popen([ROOT / 'build/ziran-run', image, role, group], env=env, stdout=sp.PIPE, text=True)


def finish(process, *expected):
    text = process.communicate(timeout=15)[0]
    assert process.returncode == 0 and all(part in text for part in expected), (expected, text)


def wait_for(ready):
    end = time.monotonic() + 8
    while not (ready() if callable(ready) else ready.exists()):
        assert time.monotonic() < end, 'a started program did not finish'
        time.sleep(.02)


def listen(group, role='receive'):
    process = start(role, group)
    assert process.stdout.readline() == 'listening\n'
    return process


with tempfile.TemporaryDirectory(prefix='zx-windows-') as home:
    image = Path(home, 'app.zx')
    env = dict(os.environ, HOME=home, XDG_RUNTIME_DIR=home, XDG_CONFIG_HOME=home, XDG_STATE_HOME=home)
    for name in ('DISPLAY', 'WAYLAND_DISPLAY', 'TAIJI_ROOT'):
        env.pop(name, None)
    sp.run([ROOT / 'ziran', 'build', ROOT / 'tests/terminal-windows/app.ts', '-o', image], check=True,
           stdout=sp.DEVNULL)
    folder = Path(home, 'ziran-terminal')

    # A guest names only commands of its own shell, never a host program.
    finish(start('start', home), 'started', '/missing/program')
    wait_for(Path(home, "it's here"))
    shell = Path(home, 'shell')
    shell.write_text('#!/bin/sh\nprintf "%s|" "$TAIJI_DIRECTORY" "$@" > "$HOME/$$.tmp"\n'
                     'mv "$HOME/$$.tmp" "$HOME/$$.guest"\n')
    shell.chmod(0o755)
    env.update(TAIJI_ROOT=home, SHELL=str(shell))
    finish(start('start', '/usr'), 'started\nstarted')
    wait_for(lambda: len(list(Path(home).glob('*.guest'))) == 2)
    assert {file.read_text() for file in Path(home).glob('*.guest')} == {
        "/usr|-c|'touch' 'it'\\''s here'|", "/usr|-c|'/missing/program'|"}
    finish(start('start', '../usr'), 'unavailable')
    env['SHELL'] = 'sh'
    finish(start('start', '/usr'), 'unavailable')
    del env['TAIJI_ROOT']
    print('Started programs run on the host, or only through the guest shell of a Taiji root')

    alone, nobody = start('alone', 'empty'), start('message', 'empty')
    receivers = [listen(group) for group in 'abc']
    senders = [start('send', 'a'), start('send-exit', 'b'), start('message', 'c')]
    finish(senders[0], 'moved')
    finish(senders[1], 'moved')
    finish(senders[2], 'accepted')
    finish(receivers[0], 'tab ✓', 'status 7')
    finish(receivers[1], 'tab ✓', 'status 7')
    finish(receivers[2], 'tabs ✓')
    finish(alone, 'kept')
    finish(nobody, 'nobody')
    print('Moved sessions keep their program, folder, screen, history and exit status')

    # A session can move on from a window that did not start it.
    last = listen('chain')
    time.sleep(.05)
    relay = listen('chain', 'relay')
    finish(start('send-exit', 'chain'), 'moved')
    finish(relay, 'moved')
    finish(last, 'relayed', 'status 7')

    # The most recently used window answers. A stopped one gives way and stays silent later.
    first = listen('order')
    time.sleep(.05)
    second = listen('order')
    second.send_signal(signal.SIGSTOP)
    finish(start('message', 'order'), 'accepted')
    finish(first, 'tabs ✓')
    second.send_signal(signal.SIGCONT)
    time.sleep(.3)
    assert second.poll() is None
    finish(start('message', 'order'), 'accepted')
    finish(second, 'tabs ✓')

    # A window can pass a message or a session on to the next one.
    taker = listen('pass')
    time.sleep(.05)
    refuser = listen('pass', 'refuse')
    finish(start('message', 'pass'), 'accepted')
    finish(taker, 'tabs ✓')
    finish(start('alone', 'pass'), 'kept')
    finish(refuser, 'refused')

    # A socket of a crashed window goes away. Each Taiji root is separate.
    crashed = listen('order')
    crashed.kill()
    crashed.communicate()
    assert len(list(folder.iterdir())) == 1
    finish(start('message', 'order'), 'nobody')
    assert not list(folder.iterdir())
    guest = listen('order')
    env['TAIJI_ROOT'] = home
    finish(start('message', 'order'), 'nobody')
    del env['TAIJI_ROOT']
    finish(start('message', 'order'), 'accepted')
    finish(guest, 'tabs ✓')

    # Data that is no message must not end the window.
    window = listen('order')
    with socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET) as peer:
        os.chdir(folder)  # Unix socket addresses are short.
        peer.connect(next(folder.iterdir()).name)
        os.chdir(ROOT)
        peer.send(b'junk')
    finish(start('message', 'order'), 'accepted')
    finish(window, 'tabs ✓')
    folder.chmod(0o755)
    finish(start('message', 'order'), 'nobody')
    print('Messages reach the last used window once, and only the same user and root')
