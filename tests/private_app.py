"""tools/private-app keeps a test away from the user's home, session and network, and ends clean."""

import os
import pwd
import signal
import subprocess
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APP = str(ROOT / 'tools/private-app')
FOLDERS = (
    'HOME',
    'XDG_DATA_HOME',
    'XDG_CONFIG_HOME',
    'XDG_CACHE_HOME',
    'XDG_STATE_HOME',
    'XDG_RUNTIME_DIR',
    'ZX_NAMESPACE_ROOT',
)
REAL = Path(pwd.getpwuid(os.getuid()).pw_dir).resolve()


def run(*command, **options):
    return subprocess.run([APP, *command], capture_output=True, text=True, timeout=90, **options)


def alive(pid):
    try:
        return Path(f'/proc/{pid}/stat').read_text().rsplit(')', 1)[1].split()[0] != 'Z'
    except OSError:
        return False


def gone(name, pids):
    end = time.monotonic() + 20
    while any(map(alive, pids)):
        assert time.monotonic() < end, f'{name}: {pids}'
        time.sleep(0.05)


def refused(*command, **options):
    done = run(*command, 'echo', 'STARTED', **options)
    assert done.returncode == 97 and 'STARTED' not in done.stdout, done
    return done.stderr


def main():
    user = dict(
        os.environ,
        DBUS_SESSION_BUS_ADDRESS='unix:path=/run/user/bus',
        GNOME_KEYRING_CONTROL='/run/user/keyring',
        SSH_AUTH_SOCK='/run/user/agent',
        WAYLAND_DISPLAY='wayland-0',
        ZX_NAMESPACE_HOME=str(REAL),
        SOME_API_TOKEN='secret',
    )
    done = run('sh', '-c', 'env -0; exit 7', env=user)
    assert done.returncode == 7, done
    seen = dict(line.split('=', 1) for line in done.stdout.split('\0') if line)
    base = Path(seen['HOME']).parent
    for name in FOLDERS:
        assert Path(seen[name]).parent == base and not Path(seen[name]).is_relative_to(REAL), name
    assert not base.exists()
    assert seen['DBUS_SESSION_BUS_ADDRESS'] != user['DBUS_SESSION_BUS_ADDRESS']
    for name in ('GNOME_KEYRING_CONTROL', 'SSH_AUTH_SOCK', 'WAYLAND_DISPLAY', 'ZX_NAMESPACE_HOME', 'SOME_API_TOKEN'):
        assert name not in seen, name

    assert '320x240 pixels' in run('-s', '-screen 0 320x240x24', 'xdpyinfo').stdout

    # The folders are empty and the network has loopback, which works, and nothing else.
    done = run('sh', '-c', 'find "$HOME/.." -type f | wc -l; ip -o link | wc -l; ip route | wc -l; ping -c1 127.0.0.1')
    assert done.stdout.split()[:3] == ['0', '1', '0'] and done.returncode == 0, done

    # The user's home is refused before anything is made there, also behind a link.
    inside = REAL / '.cache' / f'private-app-test-{os.getpid()}'
    assert 'in the home of the user' in refused('--folder', str(inside))
    with tempfile.TemporaryDirectory(prefix='private-app-', dir='/tmp') as folder:
        link = Path(folder, 'link')
        link.symlink_to(REAL)
        refused('--folder', str(link / inside.name))
        kept = Path(folder, 'kept')
        kept.mkdir()
        (kept / 'data').symlink_to(REAL)
        refused('--folder', str(kept))
        (kept / 'data').unlink()

        # A kept folder has the same records at the next start.
        assert run('--folder', str(kept), 'sh', '-c', 'echo one > "$XDG_DATA_HOME/record"').returncode == 0
        assert run('--folder', str(kept), 'sh', '-c', 'cat "$XDG_DATA_HOME/record"').stdout == 'one\n'
    assert not inside.exists() and not (REAL / inside.name).exists()

    # The caller's network is only taken when it reaches nothing but this computer.
    nested = ['unshare', '--map-root-user', '--net', APP, '--same-network', 'readlink', '/proc/self/ns/net']
    if len(Path('/proc/self/net/dev').read_text().splitlines()) > 3:
        assert 'loopback alone' in refused('--same-network')
    assert subprocess.run(nested, capture_output=True, timeout=90).returncode == 0

    # What the command leaves running ends too, and so does everything at a signal.
    done = run('sh', '-c', 'setsid sleep 300 >/dev/null 2>&1 & echo $!')
    gone('left running', [int(done.stdout)])
    helper = subprocess.Popen(
        [APP, 'sh', '-c', 'setsid sleep 300 & echo "$HOME $$ $!"; wait'], stdout=subprocess.PIPE, text=True
    )
    home, *pids = helper.stdout.readline().split()
    helper.terminate()
    assert helper.wait(60) == 128 + signal.SIGTERM
    gone('signal', [int(pid) for pid in pids])
    assert not Path(home).parent.exists()
    print("PASS apps start away from the user's records")


if __name__ == '__main__':
    main()
