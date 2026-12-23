#!/usr/bin/env python3
"""JSX supplies props to dynamic and C99 callback components."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    cache = Path(os.environ.get("XDG_CACHE_HOME", Path.home() / ".cache")) / "ziran/tests"
    cache.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="jsx-dynamic-", dir=cache) as temporary:
        work = Path(temporary)
        env = {key: value for key, value in os.environ.items()
               if key not in ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS")}
        env.update(ZIRAN_ROOT=str(ROOT), TMPDIR=temporary, HARMONY_DESKTOP_RECOVERY="0")
        (work / "ziran.toml").write_text(
            '[app]\nid="jsx-probe"\nsource="main.tsx"\napi=1\nsequence=1\n[dependencies]\n')
        (work / "views.c").write_text('''#include <ziran_value.h>
static zx_value component(zx_value props) {
  return zxv_get(props, zxv_string("value"));
}
static zx_value bound(zx_value ignored, zx_value args) {
  (void)ignored;
  return component(zxv_get(args, zxv_number(0)));
}
static void zx_module_init(void) {
  zxv_export("Bound", zxv_bind(bound, zxv_undefined()));
  zxv_export("Callback", zxv_callback(component));
}
''')
        (work / "main.tsx").write_text('''import {print} from "ziran";
import {Bound, Callback} from "./views.c";
const Dynamic: any = (props: any) => props.value;
const ns: any = {Dynamic};
function Typed(props: {value: number; children?: any}) { return props.value; }
function Empty() { return 3; }
function Branch({on, label}: {on: boolean; label: string}): any {
  return on ? (
    label
  ) : (
    <Typed value={((x: number) => x)(6)}>· Don't stop</Typed>
  );
}
const same = (on: boolean): (<T>(x: T) => T) => (x) => x;
const also: (on: boolean) => <T>(x: T) => T = (on): (<T>(x: T) => T) => (x) => x;
const text = (on: boolean, label: any): any => on ? (label) : (<b>(it's) · fine</b>);
export function main() {
  print(<Dynamic value={19}/>, <ns.Dynamic value={20}/>,
        <Typed value={1}/>, <Empty/>, <Bound value={4}/>, <Callback value={5}/>,
        <Branch on={true} label="a"/>, <Branch on={false} label="b"/>, same(true)(7), also(true)(8), text(true, 9));
}
''')
        def run(*args):
            result = subprocess.run([str(arg) for arg in args], cwd=work, env=env,
                                    capture_output=True, text=True, timeout=120)
            assert result.returncode == 0, result.stdout + result.stderr
            return result.stdout
        run(ROOT / "build/ziran-compile", "update")
        image = work / "main.zx"
        run(ROOT / "build/ziran-compile", "build", "main.tsx", "-o", image)
        assert run(ROOT / "build/ziran-run", image) == "19 20 1 3 4 5 a 6 7 8 9\n"
    print("PASS JSX props: dynamic identifier/member, typed/zero-argument, bound/positional C99 components, text after a ternary")


if __name__ == "__main__":
    main()
