"""Open the same counter from Python, Java and Lua, click it and check that it draws again.

Run: python3 tests/ui/view_languages.py. Set ZIRAN_RUN to use another runner.
"""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import subprocess
import tempfile
import time

from snackbar import BUILD, ROOT, RUNNER

PROGRAMS = {
    'counter.py': '''
from types import SimpleNamespace as props
from ziran.react import createElement, createRoot, useState
print("body")
def counter():
    count, set_count = useState(0)
    print("count", count)
    return createElement("button", props(onClick=lambda event: set_count(count + 1)), f"Count {count}")
def zx_view():
    return createElement("window", props(title="counter", w=320, h=200),
                         createElement("div", props(), createRoot(counter)))
''',
    'Counter.java': '''
import ziran.React;
interface Press { void run(Object event); }
interface Component { Object render(); }
public class Counter {
    static Object counter() {
        var count = React.useState(0);
        System.out.println("count " + count.get());
        Press press = event -> count.set((int) count.get() + 1);
        return React.createElement("button", React.props("onClick", press), "Count " + count.get());
    }
    public static Object zx_view() {
        System.out.println("body");
        Component component = Counter::counter;
        return React.createElement("window", React.props("title", "counter", "w", 320, "h", 200),
            React.createElement("div", React.props(), React.createRoot(component)));
    }
}
''',
    'counter.lua': '''--!view
local react = require("ziran/react")
local function element(tag, props, ...)
  return react.createElement(tag, table.torecord(props), table.array(...))
end
print("body")
local function counter()
  local count = react.useState(0)
  print("count " .. count[1])
  return element("button", { onClick = function() count[2](count[1] + 1) end }, "Count " .. count[1])
end
return element("window", { title = "counter", w = 320, h = 200 }, element("div", {}, react.createRoot(counter)))
''',
}
# Entries the compiler refuses, with the start of each message.
REFUSED = {
    'both.c': ('#include <zx.h>\nint main(void) { return 0; }\nValue zx_view(void) { return zx_null(); }\n',
               'choose a main function or a view, not both'),
    'later.py': ('async def zx_view():\n    return None\n', 'async zx_view'),
    'Empty.java': ('public class Empty { public static void zx_view() {} }\n',
                   'expected one static Object zx_view()'),
}


def build(directory, name, source):
    path = Path(directory) / name
    path.write_text(source)
    return subprocess.run([BUILD / 'ziran-compile', 'source', path, '-o', f'{path}.zx'], cwd=ROOT,
                          env={**os.environ, 'ZIRAN_ROOT': str(ROOT)}, capture_output=True, text=True)


def press(directory, name):
    """Return the program's output after two clicks and whether its picture changed."""
    env = {key: value for key, value in os.environ.items()
           if key not in ('WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
    server = subprocess.Popen(['Xvfb', '-displayfd', '1', '-screen', '0', '800x600x24', '-nolisten', 'tcp'],
                              stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    env.update(DISPLAY=':' + server.stdout.readline().strip(), HARMONY_DESKTOP_RECOVERY='0',
               XMODIFIERS='@im=none')
    log = Path(directory) / f'{name}.log'
    with log.open('w') as output:
        app = subprocess.Popen(['stdbuf', '-oL', RUNNER, f'{Path(directory) / name}.zx'], env=env,
                               stdout=output, stderr=subprocess.STDOUT)

    def tool(*arguments):
        return subprocess.run(['xdotool', *arguments], env=env, capture_output=True, text=True).stdout

    def picture():
        time.sleep(0.4)
        return subprocess.run(['import', '-window', window, 'rgb:-'], env=env, capture_output=True,
                              check=True).stdout

    def until(ready):
        end = time.monotonic() + 15
        while time.monotonic() < end:
            assert app.poll() is None, (name, log.read_text())
            value = ready()
            if value:
                return value
            time.sleep(0.05)
        raise AssertionError((name, log.read_text()))

    try:
        window = until(lambda: tool('search', '--onlyvisible', '--name', '^counter$').split())[-1]
        tool('mousemove', '--window', window, '25', '15')
        before = picture()
        for count in ('count 1', 'count 2'):
            tool('click', '1')
            until(lambda: count in log.read_text())
        return log.read_text().split('\n')[:-1], picture() != before
    finally:
        for process in (app, server):
            process.kill()
            process.wait()


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='views-') as directory:
        for name, (source, message) in REFUSED.items():
            result = build(directory, name, source)
            assert result.returncode and message in result.stderr, (name, result.stderr)
        for name, source in PROGRAMS.items():
            result = build(directory, name, source)
            assert not result.returncode, (name, result.stderr)
        with ThreadPoolExecutor(len(PROGRAMS)) as pool:
            for name, (lines, changed) in zip(PROGRAMS, pool.map(lambda name: press(directory, name), PROGRAMS)):
                assert lines == ['body', 'count 0', 'count 1', 'count 2'], (name, lines)
                assert changed, (name, 'the picture did not change')
                print(f'{name}: the window opens and draws each click')
