"""One GUI benchmark session: private display, scripted input, frame stamps.

Each session starts its own Xvfb, launches one app variant, records window
creation, mapping and frame production with a monotonic stamp, drives the
app through its scripted interaction phases, samples the process tree's CPU
and resident set, and tears everything down. Aggregation happens in run.py.

Frames are detected by hashing the window pixels at a throttled interval.
A smaller region around each click is polled more often until the first
change. Where X DAMAGE is available, its timestamps refine the full-window
samples. Otherwise timing accuracy is bounded by the reported poll interval.

python-xlib 0.33 has no working locking (its support.lock module returns
no-op locks), so everything that touches the display connection runs in this
one thread: the app scripts drive the wait helpers, and every wait pumps the
event queue as it polls. Stamps carry monotonic processing time; input
latencies compare two stamps taken through the same pump, so the bias
cancels.

The CPU sampler is the only background thread, and it only reads /proc.
"""

import hashlib
import os
import shutil
import subprocess
import tempfile
import threading
import time

from Xlib import X, error as xerror
from Xlib.display import Display
from Xlib.ext import damage, xtest

SCREEN = "1280x1200x24"
POLL_SECONDS = 0.0005


def _measured_cpu():
    """The benchmark CPU: CPU 31 on the 32-CPU bench box, the last CPU in
    the affinity set elsewhere (Alpha's 12-CPU bench has no CPU 31);
    ZIRAN_BENCH_CPU overrides."""
    cpu = os.environ.get("ZIRAN_BENCH_CPU")
    if cpu:
        return cpu
    try:
        return str(max(os.sched_getaffinity(0)))
    except OSError:
        return "31"


def _now():
    return time.monotonic()


MEASURED_CPU = _measured_cpu()


def _swallow(_error, _request):
    return None


def _sanitize_error_classes(display):
    """Replace bogus extension error classes with a parseable XError.

    python-xlib 0.33's randr module registers its error classes at the
    absolute codes 1..3, stomping BadRequest/BadValue/BadWindow with plain
    Exception subclasses that lack the sequence_number attribute the parser
    reads; one such packet would kill the whole event stream.
    """
    classes = display.display.error_classes
    for code, cls in list(classes.items()):
        if not issubclass(cls, xerror.XError):
            classes[code] = xerror.XError


class Xvfb:
    """A private display that dies with the session."""

    def __init__(self, index):
        self.display_name = f":{index}"
        self.lock = f"/tmp/.X{index}-lock"
        self.socket = f"/tmp/.X11-unix/X{index}"
        self.process = subprocess.Popen(
            ["Xvfb", self.display_name, "-screen", "0", SCREEN,
             "-nolisten", "tcp", "+extension", "DAMAGE", "+extension", "XTEST"],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        deadline = _now() + 10.0
        while _now() < deadline:
            if os.path.exists(self.socket):
                time.sleep(0.05)
                return
            if self.process.poll() is not None:
                raise RuntimeError(f"Xvfb {self.display_name} exited early")
            time.sleep(0.02)
        self.close()
        raise RuntimeError(f"Xvfb {self.display_name} never created its socket")

    @staticmethod
    def free_index(preferred=120):
        """The first display index whose lock and socket are both absent."""
        for index in range(preferred, preferred + 60):
            if not os.path.exists(f"/tmp/.X{index}-lock") and \
               not os.path.exists(f"/tmp/.X11-unix/X{index}"):
                return index
        raise RuntimeError("no free display index in range")

    def close(self):
        if self.process.poll() is None:
            self.process.terminate()
            try:
                self.process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait(timeout=3)
        for path in (self.lock, self.socket):
            try:
                os.remove(path)
            except FileNotFoundError:
                pass


class AppWindow:
    """The app's top-level window on the session display."""

    def __init__(self, display, window_id):
        self.display = display
        self.window = display.create_resource_object("window", window_id)
        self.damage = self.window.damage_create(damage.DamageReportNonEmpty)
        geometry = self.window.get_geometry()
        self.width = geometry.width
        self.height = geometry.height

    def hash_pixels(self):
        image = self.window.get_image(0, 0, self.width, self.height, X.ZPixmap, 0xffffffff)
        return hashlib.sha256(image.data).hexdigest()


class Session:
    """Launch one variant, run its script, collect stamps."""

    def __init__(self, app, variant, command, display_index, log_path):
        self.app = app
        self.variant = variant
        self.command = command
        self.display_index = display_index
        self.log_path = log_path
        self.stamps = []          # (kind, t_seconds_since_launch, detail)
        self.phases = []
        self.failures = []
        self.notes = []
        self.process = None
        self.xvfb = None
        self.probe = None
        self.window = None
        self._window_id = None
        self._candidates = []     # top-level windows seen, app window not yet known
        self._map_events = {}     # window id -> map event time, seen before attach
        self._mapped = False
        self._last_attach = -1.0
        self._attach_error = None
        self._last_frame_hash = None
        self._last_frame_check = 0.0
        self._frame_poll_s = 0.01
        self._damage_count = 0
        self._damage_times = []   # observed damage times not yet confirmed
        self._last_frame_t = -1.0
        self._fast_box = None     # (x, y, w, h) watched after a click
        self._last_box_hash = None
        self.t_launch = None
        self.home = None
        self.cpu_ticks = []       # (t, total_jiffies)
        self._peak_rss_kib = 0
        self.exit_status = None
        self.ru_maxrss_kib = 0
        self._stop = threading.Event()

    # -- process tree ------------------------------------------------------

    def _tree_pids(self):
        parents = {}
        for entry in os.listdir("/proc"):
            if not entry.isdigit():
                continue
            try:
                with open(f"/proc/{entry}/stat", "rb") as handle:
                    fields = handle.read().rsplit(b")", 1)[1].split()
                parents[int(entry)] = int(fields[1])
            except (OSError, IndexError, ValueError):
                continue
        tree = {self.process.pid}
        changed = True
        while changed:
            changed = False
            for pid, ppid in parents.items():
                if ppid in tree and pid not in tree:
                    tree.add(pid)
                    changed = True
        return tree

    def _sample_process_tree(self):
        page = os.sysconf("SC_PAGE_SIZE")
        try:
            tree = self._tree_pids()
        except (OSError, AttributeError):
            return
        jiffies = 0
        rss_kib = 0
        for pid in tree:
            try:
                with open(f"/proc/{pid}/stat", "rb") as handle:
                    fields = handle.read().rsplit(b")", 1)[1].split()
                jiffies += int(fields[11]) + int(fields[12])
                with open(f"/proc/{pid}/statm", "rb") as handle:
                    rss_kib = max(rss_kib, int(handle.read().split()[1]) * page // 1024)
            except (OSError, IndexError, ValueError):
                continue
        t = _now() - self.t_launch
        self.cpu_ticks.append((t, jiffies))
        self._peak_rss_kib = max(self._peak_rss_kib, rss_kib)

    def _sampler(self):
        while not self._stop.wait(0.05):
            self._sample_process_tree()

    # -- event pump ---------------------------------------------------------

    def _try_attach(self, t):
        """Attach to the app's own top-level window, retrying with backoff.

        Renderer libraries (Mesa's EGL/llvmpipe on this stack) open their own
        X connection and create a small InputOnly helper window before the
        app creates anything; that window is never mapped and can never carry
        pixels. The app's content window is the first top-level InputOutput
        window, so InputOnly candidates are dropped and damage plus pixel
        sampling attach to the first window that can show content. One failed
        attempt can follow a transient parse error; attachment must not
        depend on a single try.
        """
        if self.window is not None or self._window_id is None:
            return
        if t - self._last_attach < 0.05:
            return
        self._last_attach = t
        for window_id in list(self._candidates):
            probe_window = self.probe.create_resource_object("window", window_id)
            try:
                attrs = probe_window.get_attributes()
            except Exception:  # noqa: BLE001
                self._candidates.remove(window_id)
                continue
            if attrs.win_class != X.InputOutput:
                self._candidates.remove(window_id)
                continue
            try:
                self.window = AppWindow(self.probe, window_id)
            except Exception as exc:  # noqa: BLE001
                self._attach_error = f"{type(exc).__name__}: {exc}"
                return
            self._mapped = attrs.map_state == X.IsViewable
            if self._mapped and not any(k == "map" for k, _, _ in self.stamps):
                # The window may have mapped before attachment; the recorded
                # event time is the true map time.
                self.stamps.append(("map", self._map_events.get(window_id, t), window_id))
            # Poll pixels often enough to catch every frame without reading
            # more than ~64 MiB/s from the server.
            read_bytes = self.window.width * self.window.height * 4
            self._frame_poll_s = max(0.005, read_bytes / 64_000_000)
            self.stamps.append(("attach", t, window_id))
            return

    def _arm_fast_box(self, x, y):
        """Watch a small box at the click point; it changes within the first
        milliseconds of the response (pressed state, field, label), so the
        frame wait does not sit out the whole-window poll period."""
        if self.window is None:
            return
        size = min(140, self.window.width, self.window.height)
        if size <= 0:
            return
        bx = max(0, min(x - size // 2, self.window.width - size))
        by = max(0, min(y - size // 2, self.window.height - size))
        self._fast_box = (bx, by, size, size)
        self._last_box_hash = None
        self._last_box_check = 0.0

    def _frame_now(self):
        """Stamp frames: the fast click-region poll first, then the
        throttled whole-window poll."""
        now = _now() - self.t_launch
        box = self._fast_box
        if not self._mapped:
            return
        # A click can change content anywhere in the window. A blank click
        # region must never starve the full poll or hide subsequent inputs.
        if now - self._last_frame_check >= self._frame_poll_s:
            box = None
            self._last_frame_check = now
        elif box is not None and now - self._last_box_check >= 0.003:
            self._last_box_check = now
        else:
            return
        try:
            if box is not None:
                image = self.window.window.get_image(
                    box[0], box[1], box[2], box[3], X.ZPixmap, 0xffffffff)
            else:
                image = self.window.window.get_image(
                    0, 0, self.window.width, self.window.height,
                    X.ZPixmap, 0xffffffff)
        except xerror.BadMatch:
            # The window resized between the last geometry refresh and this
            # read; re-sync the size and let the next poll sample it.
            try:
                geometry = self.window.window.get_geometry()
                self.window.width = geometry.width
                self.window.height = geometry.height
            except Exception:  # noqa: BLE001
                pass
            self._fast_box = None
            return
        except Exception:  # noqa: BLE001
            return
        digest = hashlib.sha256(image.data).hexdigest()
        if box is not None:
            if self._last_box_hash is not None and digest != self._last_box_hash:
                # The click's first visual change: a box grab is a couple of
                # milliseconds wide, so the grab time is the frame time to
                # within the poll period.
                if now > self._last_frame_t:
                    self.stamps.append(("frame", now, None))
                    self._last_frame_t = now
                self._fast_box = None
                self._damage_times = []
                # Re-baseline the whole-window hash so the next full poll
                # does not double-stamp this frame.
                try:
                    full = self.window.window.get_image(
                        0, 0, self.window.width, self.window.height,
                        X.ZPixmap, 0xffffffff)
                    self._last_frame_hash = hashlib.sha256(full.data).hexdigest()
                    self._last_frame_check = now
                except Exception:  # noqa: BLE001
                    self._last_frame_hash = None
            self._last_box_hash = digest
            return
        pending = self._damage_times
        self._damage_times = []
        if digest != self._last_frame_hash:
            self._fast_box = None
            # The window content changed. Stamp when the app presented (the
            # earliest damage observed since the last stamp) rather than
            # when this grab ran; without damage delivery the grab time is
            # the stamp, which keeps the old whole-window-poll behavior.
            after = [t for t in pending if t > self._last_frame_t]
            stamp = min(after) if after else now
            self.stamps.append(("frame", stamp, None))
            self._last_frame_t = stamp
            self._last_frame_hash = digest

    def pump(self):
        """Drain the event queue once, stamping what matters."""
        try:
            while self.probe.pending_events():
                event = self.probe.next_event()
                t = _now() - self.t_launch
                kind = getattr(event, "type", None)
                if kind == X.CreateNotify:
                    if event.parent.id == self.probe.screen().root.id:
                        if event.window.id not in self._candidates:
                            self._candidates.append(event.window.id)
                        if self._window_id is None:
                            self._window_id = event.window.id
                            self.stamps.append(("create", t, self._window_id))
                        self._try_attach(t)
                elif kind == X.ConfigureNotify and self.window is not None:
                    if event.window.id == self.window.window.id:
                        self.window.width = event.width
                        self.window.height = event.height
                elif kind == X.MapNotify:
                    self._map_events[event.window.id] = t
                    if self.window is not None and event.window.id == self.window.window.id:
                        self._mapped = True
                        if not any(k == "map" for k, _, _ in self.stamps):
                            self.stamps.append(("map", t, event.window.id))
                elif kind == X.UnmapNotify and self.window is not None:
                    if event.window.id == self.window.window.id:
                        self._mapped = False
                elif isinstance(event, damage.DamageNotify):
                    if self.window is not None and event.drawable.id == self.window.window.id:
                        self._damage_count += 1
                        if self._mapped:
                            # The server queued this when the app presented;
                            # record when the driver observed it.
                            self._damage_times.append(t)
                elif kind == X.DestroyNotify:
                    self.stamps.append(("destroy", t, event.window.id))
                    if self.window is not None and event.window.id == self.window.window.id:
                        # Pixel work on a destroyed window only yields
                        # BadDrawable; drop it so a replacement window can be
                        # attached instead.
                        self.window = None
                        self._mapped = False
                        self._candidates = []
                        self._map_events = {}
                        self._window_id = None
        except Exception:  # noqa: BLE001
            pass
        if self.window is None:
            self._try_attach(_now() - self.t_launch)
        elif self._window_id is not None:
            self._frame_now()

    # -- input ---------------------------------------------------------------

    def click(self, x, y):
        xtest.fake_input(self.probe, X.MotionNotify, x=x, y=y)
        self.probe.flush()
        t = _now() - self.t_launch
        xtest.fake_input(self.probe, X.ButtonPress, 1)
        self.probe.flush()
        xtest.fake_input(self.probe, X.ButtonRelease, 1)
        self.probe.flush()
        self.probe.sync()
        self.stamps.append(("click", t, [x, y]))
        self._arm_fast_box(x, y)
        return t

    def type_text(self, text, delay=0.09):
        stamps = []
        for char in text:
            keycode = self.probe.keysym_to_keycode(ord(char))
            if not keycode:
                self.notes.append(f"no keycode for {char!r}")
                continue
            t = _now() - self.t_launch
            xtest.fake_input(self.probe, X.KeyPress, keycode)
            self.probe.flush()
            xtest.fake_input(self.probe, X.KeyRelease, keycode)
            self.probe.flush()
            stamps.append((char, t))
            # Observe this key's frames before the next key is sent.
            self.settle(delay)
        self.probe.sync()
        self.stamps.append(("type", stamps[0][1] if stamps else _now() - self.t_launch,
                            "".join(c for c, _ in stamps)))
        return stamps

    def key(self, keysym_name):
        from Xlib import XK  # noqa: PLC0415
        keysym = XK.string_to_keysym(keysym_name)
        keycode = self.probe.keysym_to_keycode(keysym)
        t = _now() - self.t_launch
        if keycode:
            xtest.fake_input(self.probe, X.KeyPress, keycode)
            self.probe.flush()
            xtest.fake_input(self.probe, X.KeyRelease, keycode)
            self.probe.flush()
            self.probe.sync()
        self.stamps.append(("key", t, keysym_name))
        return t

    def scroll(self, x, y, clicks=3, down=True, pause=0.12):
        button = 5 if down else 4
        for _ in range(clicks):
            t = _now() - self.t_launch
            xtest.fake_input(self.probe, X.MotionNotify, x=x, y=y)
            self.probe.flush()
            xtest.fake_input(self.probe, X.ButtonPress, button)
            self.probe.flush()
            xtest.fake_input(self.probe, X.ButtonRelease, button)
            self.probe.flush()
            self.probe.sync()
            self.stamps.append(("scroll", t, [x, y, "down" if down else "up"]))
            self.settle(pause)

    # -- step helpers used by app scripts -------------------------------------

    def frame_after(self, after_t):
        """The first frame stamp strictly after after_t, or None."""
        for kind, t, _ in self.stamps:
            if kind == "frame" and t > after_t:
                return t
        return None

    def wait_for_frame(self, after_t, budget=2.0):
        """Pump until a frame stamp lands after after_t; returns its time or None."""
        deadline = _now() + budget
        while _now() < deadline:
            self.pump()
            landed = self.frame_after(after_t)
            if landed is not None:
                return landed
            if self.process.poll() is not None:
                return None
            time.sleep(POLL_SECONDS)
        return None

    def wait_for_window(self, budget=20.0):
        deadline = _now() + budget
        while _now() < deadline and self.window is None:
            self.pump()
            if self.process.poll() is not None:
                return None
            time.sleep(POLL_SECONDS)
        if self.window is not None:
            self.hover_sweep()
        return self.window

    def hover_sweep(self):
        """Move the pointer across the window once.

        Apps repaint on pointer motion, and the desktop always provides a
        hover before use; the sweep gives private-display sessions the same
        first content-bearing frame instead of benchmarking a bare clear.
        """
        if self.window is None:
            return
        width, height = self.window.width, self.window.height
        points = [(2, 2), (width // 2, height // 2), (width - 3, height - 3),
                  (width - 3, 2), (2, height - 3), (width // 2, height // 2)]
        for x, y in points:
            xtest.fake_input(self.probe, X.MotionNotify, x=x, y=y)
            self.probe.flush()
            self.pump()
            time.sleep(0.04)
        self.probe.sync()
        self.stamps.append(("hover", _now() - self.t_launch, [width, height]))

    def settle(self, seconds):
        deadline = _now() + seconds
        while _now() < deadline:
            self.pump()
            if self.process.poll() is not None:
                return
            time.sleep(POLL_SECONDS)

    def record_phase(self, name, start_t, end_t):
        frames = [t for kind, t, _ in self.stamps if kind == "frame" and start_t <= t < end_t]
        intervals = [b - a for a, b in zip(frames, frames[1:])]
        record = {
            "name": name,
            "start_s": round(start_t, 6),
            "end_s": round(end_t, 6),
            "frames": len(frames),
            "interval_ms": [round(i * 1000, 3) for i in intervals],
        }
        self.phases.append(record)
        return record

    def note(self, text):
        self.notes.append(text)

    def fail(self, step, reason):
        self.failures.append({"step": step, "reason": reason})

    def content_hash(self):
        if self.window is None:
            return None
        try:
            return self.window.hash_pixels()
        except Exception as exc:  # noqa: BLE001
            self.fail("pixel-read", str(exc))
            return None

    # -- main ------------------------------------------------------------------

    def run(self, script):
        self.xvfb = Xvfb(self.display_index)
        log = None
        try:
            self.probe = Display(self.xvfb.display_name)
            self.probe.set_error_handler(_swallow)
            _sanitize_error_classes(self.probe)
            # Query the extensions once: python-xlib initializes an
            # extension's request/error tables on first query, and
            # damage_create fails without that initialization.
            if not self.probe.has_extension("DAMAGE"):
                raise RuntimeError("no DAMAGE extension on the private display")
            self.probe.has_extension("XTEST")
            root = self.probe.screen().root
            root.change_attributes(event_mask=X.SubstructureNotifyMask)
            self.probe.flush()

            self.home = tempfile.mkdtemp(prefix="gui-bench-home-")
            env = dict(os.environ)
            for name in ("WAYLAND_DISPLAY", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS"):
                env.pop(name, None)
            env["HARMONY_DESKTOP_RECOVERY"] = "0"
            env["XMODIFIERS"] = "@im=none"
            env["HOME"] = self.home
            env["XDG_DATA_HOME"] = os.path.join(self.home, ".local", "share")
            env["XDG_CONFIG_HOME"] = os.path.join(self.home, ".config")
            env["XDG_CACHE_HOME"] = os.path.join(self.home, ".cache")
            os.makedirs(env["XDG_DATA_HOME"], exist_ok=True)
            os.makedirs(env["XDG_CONFIG_HOME"], exist_ok=True)
            os.makedirs(env["XDG_CACHE_HOME"], exist_ok=True)
            env["DISPLAY"] = self.xvfb.display_name

            log = open(self.log_path, "wb")
            self.t_launch = _now()
            self.process = subprocess.Popen(
                ["taskset", "-c", _measured_cpu(), *self.command],
                cwd=self.app["cwd"], env=env,
                stdout=log, stderr=subprocess.STDOUT)
            self.stamps.append(("launch", 0.0, self.process.pid))

            sampler = threading.Thread(target=self._sampler, daemon=True)
            sampler.start()

            script(self)
        finally:
            self._stop.set()
            if self.process is not None and self.process.poll() is None:
                self.exit_status = "killed"
                self.process.terminate()
                try:
                    self.process.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    self.process.kill()
                    self.process.wait(timeout=3)
                self.stamps.append(("terminate", _now() - self.t_launch, None))
            elif self.process is not None:
                self.exit_status = self.process.returncode
            if self.process is not None:
                try:
                    _pid, status, usage = os.wait4(self.process.pid, 0)
                    self.ru_maxrss_kib = usage.ru_maxrss
                    if self.exit_status == "killed":
                        self.exit_status = f"sigterm({status})"
                except ChildProcessError:
                    pass
            if log is not None:
                log.close()
            if self.probe is not None:
                try:
                    self.probe.close()
                except Exception:  # noqa: BLE001
                    pass
            if self.xvfb is not None:
                self.xvfb.close()
            if self.home:
                shutil.rmtree(self.home, ignore_errors=True)
        return self
