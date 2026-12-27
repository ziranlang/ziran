"""Drive only an X server created here, with disposable per-arm storage."""
from contextlib import contextmanager, ExitStack
import csv
import gzip
import io
import json
import os
from pathlib import Path
import select
import signal
import subprocess as sp
import tempfile
import time

from Xlib import X, display, error
from Xlib.protocol.event import ClientMessage
from baseline import A, B, ROOT, HOST, OUT, IMAGES, digest, sha
from baseline_proc import sample, tree, rollup


@contextmanager
def process(command, **options):
    app = sp.Popen(command, start_new_session=True, **options)
    try:
        yield app
    finally:
        if app.poll() is None:
            os.killpg(app.pid, signal.SIGTERM)
            try:
                app.wait(3)
            except sp.TimeoutExpired:
                os.killpg(app.pid, signal.SIGKILL)
                app.wait()


@contextmanager
def server():
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS', 'WORKBOOK_PROFILE'):
        os.environ.pop(key, None)
    os.environ['HARMONY_DESKTOP_RECOVERY'] = '0'
    r, w = os.pipe()
    with process(['Xvfb', '-displayfd', str(w), '-screen', '0', '1280x900x24', '-nolisten', 'tcp'], pass_fds=(w,)):
        os.close(w)
        with os.fdopen(r) as pipe:
            if not select.select([pipe], [], [], 8)[0]:
                raise TimeoutError('Xvfb')
            name = ':' + str(int(pipe.readline()))
        conn = display.Display(name)
        try:
            yield name, conn
        finally:
            conn.close()


def profile(home, name):
    home.mkdir(mode=0o700)
    return dict(os.environ, DISPLAY=name, HOME=str(home), WERK_DATA=str(home/'werk'),
                ENTITY_DATA=str(home/'entity'), XDG_RUNTIME_DIR=str(home), LC_ALL='C.UTF-8',
                **{f'XDG_{k}_HOME': str(home/k) for k in ('CACHE','CONFIG','STATE','DATA')})


def values(env, path):
    text = sp.check_output(['ssconvert', '-T', 'Gnumeric_stf:stf_csv', path, 'fd://1'],
                           env=env, text=True, timeout=10)
    return next(csv.reader(io.StringIO(text)))


def fixture(env, kind, seed):
    home = Path(env['HOME'])
    path = home/('werk/apps/workbook/documents/workbook.gnumeric' if kind == 'B' else 'a.gnumeric')
    path.parent.mkdir(parents=True, exist_ok=True)
    source = home/'input.csv'
    source.write_text(f'{seed},=A1*2\n')
    sp.run(['ssconvert', source, path], env=env, check=True, timeout=10)
    check(env, path, seed)
    return path


def check(env, path, seed):
    actual = values(env, path)
    if actual != [str(seed), str(seed*2)]:
        raise ValueError(f'generated document check failed for {seed}: {actual}')


def pixels(window):
    size = window.get_geometry()
    frame = window.get_image(0, 0, size.width, size.height, X.ZPixmap, 0xffffffff).data
    return sha(frame) if len(set(frame[::4])) > 8 else None


def focus(conn, window):
    window.configure(stack_mode=X.Above)
    window.set_input_focus(X.RevertToParent, X.CurrentTime)
    conn.sync()


def keys(env, *names):
    sp.run(['xdotool', 'key', '--delay', '65', *names], env=env, check=True, timeout=6)


def close(conn, window, proc):
    delete = conn.intern_atom('WM_DELETE_WINDOW')
    if delete not in (window.get_wm_protocols() or []):
        raise RuntimeError('no WM_DELETE_WINDOW')
    window.send_event(ClientMessage(window=window, client_type=conn.intern_atom('WM_PROTOCOLS'),
                                    data=(32, [delete, X.CurrentTime, 0, 0, 0])))
    conn.flush()
    if proc.wait(timeout=10):
        raise RuntimeError('unclean exit')


def checkpoint(run, active, label, ledger):
    seen = set()
    total = 0
    for arm, app in active.items():
        for pid in tree(app['proc'].pid):
            if pid in seen:
                raise RuntimeError('duplicate pid')
            seen.add(pid)
            try:
                for attempt in range(4):
                    info, rows = sample(pid)
                    if not rows[0]['outside']:
                        break
            except (ProcessLookupError, FileNotFoundError, PermissionError):
                if not label.startswith('launch'):
                    raise
                continue
            meta = dict(run=run['run'], arm=arm, checkpoint=label, **info,
                        frame_ms=app.get('frame_ms'), document=digest(app['path']) if app['path'] else None)
            if rows[0]['outside']:
                run['reject'].append('jitter '+label)
            if rows[0]['SwapPss']:
                run['reject'].append('swap '+label)
            if pid == app['proc'].pid:
                app['identity'] = app.get('identity', info['start_ticks'])
                if app['identity'] != info['start_ticks']:
                    raise RuntimeError('PID changed across checkpoints')
            total += rows[0]['Pss']
            ledger.extend(dict(meta, **row) for row in rows)
    if label in ('idle', 'recalc', 'undo-save'):
        for proc in Path('/proc').glob('[0-9]*/comm'):
            if int(proc.parent.name) in seen:
                continue
            try:
                name = proc.read_text().strip()
            except (FileNotFoundError, ProcessLookupError, PermissionError):
                continue
            if name == 'ziran-ui':
                try:
                    with proc.with_name('cmdline').open('rb') as args:
                        # The driver passes the image name as argv[0], mapping a memfd.
                        workbook = args.read(4096).split(b'\0', 1)[0].endswith(b'workbook.zx')
                except FileNotFoundError:
                    continue
                except (ProcessLookupError, PermissionError):
                    workbook = True
                if not workbook:
                    background = run.setdefault('other_ui', {})
                    background[label] = background.get(label, 0) + 1
                    continue
            if name in ('werk', 'ziran-ui'):
                run['reject'].append('concurrent '+name+' '+label)
    if active and not total:
        run['reject'].append('empty tree '+label)
    run['pss'][label] = total


def launch_pss(pid):
    total = 0
    for child in tree(pid):
        memory = rollup(child)
        if memory['SwapPss']:
            raise RuntimeError('swap before first frame')
        total += memory['Pss']
    return total


def opened(conn, app, previous):
    root = conn.screen().root
    proc = app['proc']
    peak = 0
    while time.monotonic()-app['start'] < 180:
        if proc.poll() is not None:
            raise RuntimeError(f'exited {proc.returncode} before frame')
        try:
            peak = max(peak, launch_pss(proc.pid))
        except (FileNotFoundError, ProcessLookupError, PermissionError):
            pass
        for window in root.query_tree().children:
            if window.id in previous:
                continue
            try:
                attrs = window.get_attributes()
                if attrs.map_state == X.IsViewable and not attrs.override_redirect and pixels(window):
                    app.update(window=window, frame_ms=round(1000*(time.monotonic()-app['start']), 2), peak=peak)
                    focus(conn, window)
                    return
            except (error.BadWindow, error.BadMatch):
                pass
        time.sleep(.025)
    raise TimeoutError('first frame')


def native_environment(env):
    env["XDG_CACHE_HOME"] = os.environ.get("XDG_CACHE_HOME", str(Path.home()/".cache"))
    env["SQLITE_HOME"] = str(Path.home()/".local/sqlite3")
    env["PKG_CONFIG_PATH"] = sp.check_output(["sh", ROOT/"tools/native-env", "--print-pkg-config-path"], text=True)
    env["ZIRAN_ROOT"] = str(ROOT)
    env["BUILD_DIR"] = str(ROOT/"build")


def launch(stack, conn, env, kind, path):
    if kind == "A":
        native_environment(env)
    command = {'A': ['../../ziran/ziran', 'run', 'build/workbook.zx', '--', path],
               'B': [HOST, '--app', 'workbook'], 'C': [HOST, '--app', 'calculator'],
               'D': [HOST, '--app', 'calendar']}[kind]
    previous = {w.id for w in conn.screen().root.query_tree().children}
    start = time.monotonic()
    proc = stack.enter_context(process(command, env=env, cwd=A if kind == 'A' else B))
    return dict(proc=proc, path=path, env=env, start=start), previous


def scenario(order, run, ledger, *, after_close=None):
    with tempfile.TemporaryDirectory() as tmp, server() as (name, conn), ExitStack() as stack:
        active = {}
        for i, kind in enumerate(order):
            arm = kind if kind not in active else kind+'2'
            env = profile(Path(tmp)/arm, name)
            path = fixture(env, kind, 17+i) if kind in 'AB' else None
            app, previous = launch(stack, conn, env, kind, path)
            active[arm] = app
            app['value'] = 41+i
            time.sleep(.012)
            checkpoint(run, active, 'launch-'+arm, ledger)
            opened(conn, app, previous)
            app['peak'] = max(app['peak'], run['pss']['launch-'+arm] if len(active)==1 else 0)
            run['startup'][arm] = dict(frame_ms=app['frame_ms'], sampled_peak_pss=app['peak'])
            checkpoint(run, active, 'frame-'+arm, ledger)
            time.sleep(1)
        for arm, app in active.items():
            focus(conn, app['window'])
            env = app['env']
            if arm == 'B':
                keys(env, 'Tab', 'Tab')
            old = pixels(app['window'])
            if app['path']:
                keys(env, 'ctrl+Home', *str(app['value']), 'Return', 'ctrl+s')
            else:
                keys(env, 'Tab', 'Tab', 'Right')
            time.sleep(.4)
            if old == pixels(app['window']):
                raise RuntimeError('no visible edit '+arm)
            if app['path']:
                check(env, app['path'], app['value'])
        checkpoint(run, active, 'recalc', ledger)
        for arm, app in active.items():
            if app['path']:
                focus(conn, app['window'])
                keys(app['env'], 'ctrl+Home', '9', 'Return', 'ctrl+z', 'ctrl+s')
                time.sleep(.4)
                check(app['env'], app['path'], app['value'])
        checkpoint(run, active, 'undo-save', ledger)
        time.sleep(1)
        checkpoint(run, active, 'idle', ledger)
        for arm in list(active):
            app = active.pop(arm)
            close(conn, app['window'], app['proc'])
            run['exit'][arm] = app['proc'].returncode
            if app['path']:
                check(app['env'], app['path'], app['value'])
            checkpoint(run, active, 'closed-'+arm, ledger)
            if active and after_close is not None:
                after_close(conn, active)


def binaries(order):
    paths = []
    if 'A' in order:
        paths.extend([ROOT/'build/ziran-compile', ROOT/'build/ziran-ui', IMAGES[0]])
    if any(k in order for k in 'BCD'):
        paths.extend([HOST, IMAGES[-1]])
    return {p.name: digest(p) for p in paths}


def pilot(args):
    os.umask(0o077)
    if 'ZX_BENCH_BORROW_GUEST' in os.environ and 'ZX_BASELINE_OUT' not in os.environ:
        raise ValueError('candidate needs a separate ZX_BASELINE_OUT')
    for order in args or ['A', 'B', 'AB', 'BA', 'AA', 'CD']*3:
        run = dict(driver='launcher', run=f'{order}-{time.time_ns()}', pss={}, reject=[], startup={}, exit={})
        run['binaries'] = binaries(order)
        run['borrow'] = 'ZX_BENCH_BORROW_GUEST' in os.environ
        ledger = []
        try:
            scenario(order, run, ledger)
        except Exception as exc:
            run['reject'].append(type(exc).__name__)
            print('rejected', order, str(exc)[:200], flush=True)
            raise
        finally:
            if run['binaries'] != binaries(order):
                run['reject'].append('binary drift')
            with gzip.open(OUT/'ledger.jsonl.gz', 'at', compresslevel=3) as stream:
                for row in ledger:
                    row['exit'] = run['exit'].get(row['arm'])
                    print(json.dumps(row, separators=(',', ':')), file=stream)
            with (OUT/'runs.jsonl').open('a') as stream:
                print(json.dumps(run), file=stream)
            print(run, flush=True)
