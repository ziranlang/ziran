"""Check Lua OS reachability and the boundary for native export lookup."""

import json
import os
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / "build/ziran-compile"
RUNNER = ROOT / "build/ziran-run"
ENV = dict(os.environ, ZIRAN_ROOT=str(ROOT), TZ="UTC", LUA_LINK_TEST="ok")


def run(*args):
    return subprocess.check_output(args, cwd=ROOT, env=ENV, timeout=60)


def check(work, name, program, expected=None):
    source = work / name
    image = work / "case.zx"
    source.write_text(program)
    run(COMPILER, "build", source, "-o", image)
    if expected is not None:
        actual = run(RUNNER, image).decode()
        assert actual == expected, (name, actual)
    details = json.loads(run(COMPILER, "inspect", image, "--details"))
    return {f["name"] for f in details["functionTable"]}


def main():
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        linked = check(
            work,
            "direct.lua",
            'print(os.getenv("LUA_LINK_TEST"), _G.os.difftime(12, 8))',
            "ok\t4\n",
        )
        assert {"os_getenv", "os_difftime"} <= linked
        assert not {"os_date", "os_execute", "string_gsub", "base_loadfile"} & linked
        check(work, "computed.lua", 'local key="date"; print(os[key]("!%Y",0))', "1970\n")
        check(
            work,
            "alias.lua",
            "local o=os; print(type(o.remove),type(o.clock),type(o.time))",
            "function\tfunction\tfunction\n",
        )
        check(
            work,
            "unicode.lua",
            'print(os.date("!世界 %Y",0), ("abc"):upper())',
            "世界 1970\tABC\n",
        )
        (work / "other.lua").write_text("os.date=nil; return os.difftime")
        check(
            work,
            "shared.lua",
            'local f=require("./other.lua"); print(type(os.date), f(7, 2))',
            "nil\t5\n",
        )
        check(work, "mutate.lua", "os.time=function() return 37 end; print(os.time())", "37\n")
        check(
            work,
            "names.lua",
            "local f=os.difftime; print(type(f),type(os.getenv), type(os.date))",
            "function\tfunction\tfunction\n",
        )
        check(
            work,
            "format.lua",
            'print(os.date("!%Y-%m-%d",0),os.date("!",0)=="", os.date("!*t",0).year)',
            "1970-01-01\ttrue\t1970\n",
        )
        # A native with a similar name can still discover arbitrary callbacks.
        for native, retained in [("host.getenv", False), ("host.getenvExtra", True)]:
            (work / "binding.c").write_text(
                f"""#include <zx.h>
static zx_value extra(zx_value x) {{ return x; }}
static zx_value entry(zx_value x) {{ return zxv_native("{native}"); }}
static void zx_module_init(void) {{
  zxv_export("entry", zxv_callback(entry));
  zxv_export("extra", zxv_callback(extra));
}}
"""
            )
            linked = check(
                work,
                "main.ts",
                'import {entry} from "./binding.c"; export function main(){entry(1);}',
            )
            assert ("extra" in linked) == retained, native
    print("Lua OS and native export reachability passed")


if __name__ == "__main__":
    main()
