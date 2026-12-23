"""tools/private-app keeps a test away from the user's home, session and network, and ends clean."""

import os
import pwd
import re
import shutil
import signal
import socket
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


def connects(path):
    """Whether a program inside reaches the socket at PATH."""
    script = f"import socket; socket.socket(socket.AF_UNIX).connect('{path}'); print('REACHED')"
    done = run('python3', '-c', script)
    assert 'REACHED' in done.stdout or 'PermissionError' in done.stderr, done
    return 'REACHED' in done.stdout


def closed():
    """The kernel keeps the app from the user's sockets and records, also when it knows their paths."""
    with tempfile.TemporaryDirectory(prefix='private-app-', dir='/tmp') as folder:
        path = str(Path(folder, 'bus'))
        with socket.socket(socket.AF_UNIX) as server:
            server.bind(path)
            server.listen()
            with socket.socket(socket.AF_UNIX) as client:
                client.connect(path)
            assert not connects(path)
    for path in (f'/run/user/{os.getuid()}/bus', '/run/dbus/system_bus_socket'):
        if Path(path).exists():
            assert not connects(path), path

    # A made-up home; /var/tmp because the app may make files next to its own folder in /tmp.
    with tempfile.TemporaryDirectory(prefix='private-app-', dir='/var/tmp') as folder:
        for name in ('.local/share/app', '.local/bin', '.config', 'Pictures', 'project'):
            Path(folder, name).mkdir(parents=True)
            Path(folder, name, 'file').write_text('text')
        Path(folder, 'project', 'ziran.toml').touch()
        user = dict(env=dict(os.environ, HOME=folder), cwd=f'{folder}/project')
        for name, seen in (
            ('.local/share/app', False),
            ('.config', False),
            ('Pictures', False),
            ('.local/bin', True),
            ('project', True),
        ):
            assert (run('cat', f'{folder}/{name}/file', **user).stdout == 'text') == seen, name
            assert run('sh', '-c', f'echo new > {folder}/{name}/file', **user).returncode, name
            assert run('rm', '-f', f'{folder}/{name}/file', **user).returncode, name
            assert Path(folder, name, 'file').read_text() == 'text'

    # Other disks are closed but for the checkouts; only the folders above them are tried.
    probe = "import os; os.listdir('%s')"
    for path in ('/mnt', '/media', '/srv', f'/run/user/{os.getuid()}'):
        if Path(path).is_dir():
            assert 'PermissionError' in run('python3', '-c', probe % path).stderr, path
    assert run('cat', APP).stdout.startswith('#!')

    # A test has the rights of a user, not those of root.
    with tempfile.TemporaryDirectory(prefix='private-app-', dir='/tmp') as folder:
        os.chmod(folder, 0)
        assert run('id', '-u').stdout.strip() == str(os.getuid())
        assert os.getuid() == 0 or 'PermissionError' in run('python3', '-c', probe % folder).stderr
        os.chmod(folder, 0o700)

    # Whoever asks for the keyring gets a new, open one without the user's collections.
    if shutil.which('gnome-keyring-daemon') and shutil.which('gdbus'):
        done = run('gdbus', 'call', '--session', '--dest', 'org.freedesktop.secrets',
                   '--object-path', '/org/freedesktop/secrets', '--method',
                   'org.freedesktop.DBus.Properties.Get', 'org.freedesktop.Secret.Service', 'Collections')
        assert set(re.findall(r'collection/(\w+)', done.stdout)) == {'login', 'session'}, done
        done = run('gdbus', 'call', '--session', '--dest', 'org.freedesktop.secrets',
                   '--object-path', '/org/freedesktop/secrets/collection/login', '--method',
                   'org.freedesktop.DBus.Properties.GetAll', 'org.freedesktop.Secret.Collection')
        assert "'Locked': <false>" in done.stdout and "'Items': <@ao []>" in done.stdout, done


def main():
    done = run('echo', 'STARTED')
    if 'needs Landlock' in done.stderr:
        assert done.returncode == 97 and 'STARTED' not in done.stdout, done
        print(f'NOT TESTED private apps: this computer cannot start one, and it was refused: {done.stderr.strip()}')
        return
    assert done.stdout == 'STARTED\n', done
    closed()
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

    # A command that starts too much ends here, not at the limit of its session.
    many = 'i=0; while [ $i -lt 1700 ]; do sleep 60 & i=$((i+1)); done; wait; echo STAYED'
    done = run('sh', '-c', many)
    assert done.returncode == 96 and 'STAYED' not in done.stdout, done
    assert 'processes and threads' in done.stderr, done
    # Processes whose parent has ended are collected.
    left = 'i=0; while [ $i -lt 9 ]; do sh -c "sleep 0.1 &"; i=$((i+1)); done; sleep 1; ps -eo stat,comm'
    assert not re.search(r'^Z.*sleep', run('sh', '-c', left).stdout, re.MULTILINE)

    assert '320x240 pixels' in run('-s', '-screen 0 320x240x24', 'xdpyinfo').stdout

    # The folders hold only the new keyring, and the network has loopback, which works, and nothing else.
    done = run('sh', '-c', 'find "$HOME/.." -type f ! -path "*/keyrings/*" | wc -l; ip -o link | wc -l; ip route | wc -l')
    assert done.stdout.split() == ['0', '1', '0'], done
    script = "import socket as s; o = s.create_server(('127.0.0.1', 0)); s.create_connection(o.getsockname())"
    assert run('python3', '-c', script).returncode == 0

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
