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
        linked = check(
            work,
            "scalar.lua",
            'local t=os.clock(); print(type(t), t>=0, os.difftime(-4.8,2.2), '
            'os.difftime(17), type(os.time()))',
            "number\ttrue\t-6\t17\tnumber\n",
        )
        assert {"os_difference", "os_timestamp"} <= linked
        assert not {"os_prepare", "base_print", "os_init_host", "os_time"} & linked
        linked = check(work, "clock.lua", "print(type(os.clock()))", "number\n")
        assert not {"os_prepare", "os_clock", "base_print"} & linked
        linked = check(
            work,
            "calendar.lua",
            'local y=1970; local t=os.time{day=1,month=1,year=y}; '
            'print(t, t-os.time{min=1,year=y,month=1,day=1,hour=0,sec=2,isdst=false}, '
            'os.date("!世界 %Y",0), os.date("!*t",-1).sec, os.date("!*t",0).wday, '
            'os.date("!*t",0).yday, type(os.date("!",0)), os.date("*t",0).day, os.date("%H",0))',
            "43200\t43138\t世界 1970\t59\t5\t1\tstring\t1\t00\n",
        )
        assert {"os_scalar_time", "os_component_date", "os_date_field"} <= linked
        assert not {"os_prepare", "os_field", "arith_entry", "os_set"} & linked
        linked = check(
            work,
            "constant_utc.lua",
            'local stamp=951782400+3661; print(os.date("!%a %B %e %Y %H:%M:%S %% 世界",stamp), '
            'os.date("!*t", stamp).yday,os.date("!*t",-1).wday,os.date("!%Y",-1))',
            "Tue February 29 2000 01:01:01 % 世界\t60\t4\t1969\n",
        )
        assert not {"os_component_date", "os_date_field", "os_breakdown", "os_init_host"} & linked
        check(
            work,
            "print_runs.lua",
            'print("",os.date("!%Y",0),os.date("%Y",0),"世界",-42,"",'
            'os.date("!*t",-1).month,os.date("!%Y",1e18),"a\\0b","")',
            "\t1970\t1970\t世界\t-42\t\t12\tnil\ta\0b\t\n",
        )
        linked = check(
            work,
            "components.lua",
            'print(os.date("!%A %B %e 世界 %% %",-1),os.date("!%Y",1e18))',
            "Wednesday December 31 世界 % %\tnil\n",
        )
        assert "os_component_date" in linked
        assert not {"os_conversion", "os_mktime", "os_iso_week"} & linked
        for count in (63, 64):
            linked = check(
                work,
                "length.lua",
                'print(os.date("xx' + '%Y' * count + '",0))',
                "xx" + "1970" * count + "\n",
            )
            assert ("os_component_date" if count == 63 else "os_scalar_date") in linked
        linked = check(work, "compound.lua", 'print(os.date("!%F %T",0))', "1970-01-01 00:00:00\n")
        assert {"os_scalar_date", "os_conversion"} <= linked
        linked = check(
            work,
            "civil.lua",
            'print(os.time{year=2001,month=3,day=1}-os.time{year=2001,month=2,day=28}, '
            'os.time{day=1,year=1971,month=1,hour=0})',
            "86400\t31536000\n",
        )
        assert "os_civil_time" in linked
        assert not {"os_mktime", "os_init_host", "format_number"} & linked
        linked = check(
            work,
            "date_type.lua",
            'print(type(os.date("!%Y",1e18)),type(os.date()),type(os.date("!%%s",0)))',
            "nil\tstring\tstring\n",
        )
        assert "os_date_type" in linked and "os_conversion" not in linked
        linked = check(
            work,
            "local_type.lua",
            'print(type(os.date()),type(os.date("%Y",0)),type(os.date("%H",1e18)))',
            "string\tstring\tnil\n",
        )
        assert "os_local_date_type" in linked
        assert not {"os_breakdown", "os_utc_fields", "os_conversion"} & linked
        linked = check(work, "zone.lua", 'print(os.date("!%Z",0))', "GMT\n")
        assert "os_zone_date" in linked
        check(
            work,
            "nil.lua",
            'local t=os.time{year=1969,month=12,day=31,hour=23,min=59,sec=59}; '
            'local s=os.date("!%Y",1e18); print(t,type(t),s,type(s),t==nil,s==nil)',
            "nil\tnil\tnil\tnil\ttrue\ttrue\n",
        )
        check(
            work,
            "fallback.lua",
            'local type=function(x) return 41 end; '
            'print(type(os.clock()),os.time{year="1970",month=1,day=1},os.difftime("8",3))',
            "41\t43200\t5\n",
        )
        for expression, message in [
            ('os.date("!*t",1e18).month', "attempt to index a nil value"),
            ("os.time{year=1969,month=12,day=31,hour=23,min=59,sec=59}+1",
             "attempt to perform arithmetic on a nil value"),
        ]:
            check(work, "failure.lua", f"print({expression})")
            failure = subprocess.run(
                [RUNNER, work / "case.zx"], cwd=ROOT, env=ENV, capture_output=True, timeout=60
            )
            assert failure.returncode and f"failure.lua:1: {message}" in failure.stderr.decode(), failure
        # A native with a similar name can still discover arbitrary callbacks.
        for native, retained in [
            ("host.getenv", False),
            ("host.getenvExtra", True),
            ("host.terminal", False),
            ("host.terminals", True),
            ("host.interfaces", False),
            ("host.interface", True),
            ("host.interfacesExtra", True),
            ("host.Terminal", True),
            ("time.clock", False),
            ("time.clockExtra", True),
            ("time.zoneFile", False),
            ("time.zoneFiles", True),
            ("time.zonefile", True),
        ]:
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
