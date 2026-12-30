#!/usr/bin/env python3
"""Bootstrap reachability, sizes and behavior on saved and native ZX01 images.

Use the already-built shared compiler; this test never rebuilds it. Temporary
source inputs are removed on every exit; final images use the normal build/.
"""

import argparse
import gzip
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests"))
from image_lines import without_lines

COMPILER = ROOT / "build/ziran-compile"
RUNNER = ROOT / "build/zx-core"
ENV = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_BUILD_JOBS="1")
ENV.pop("ZIRAN_NATIVE_PROFILE", None)
ENV.pop("ZIRAN_NATIVE_COUNTS", None)

CASES = {
    "constant": ("return 42", "", False, False),
    "constant-string": ('return "answer"', "", False, False),
    "literal-print": ('print("plain text")', "plain text\n", False, False),
    "global-literal": ('_G.print("plain text")', "plain text\n", False, False),
    "global-literal-bytes": ('_G.print("a\\0\\195\\169")', "a\0é\n", False, False),
    "literal-unicode": ('print("é 世界 🐈")', "é 世界 🐈\n", False, False),
    "replace-print": ('local write=print; print=function(s) write("new",s) end; print("text")',
                      "new\ttext\n", True, False),
    "print": ("print(42)", "42\n", False, False),
    "print-empty": ("print()", "\n", False, False),
    "print-branches": ('local n=3;if n>2 then print(n+1) else print(n+2) end', "4\n", False, False),
    "print-number-merge": ('local n=3;if n>2 then n=4 else n=5 end;print(n)', "4\n", False, False),
    "print-nested-merge": ('local n=1;if n<0 then n=2 elseif n>0 then n=3 else n=4 end;print(n)', "3\n", False, False),
    "print-same-merge": ('local n=1;if n>0 then n=4 else n=4 end;print(n)', "4\n", False, False),
    "print-signed-zero": ('local n=1;if n>0 then n=-0 else n=0 end;print(n)', "-0\n", False, False),
    "print-mixed-merge": ('local n=1;if n==1 then n="7" else n=2 end;print(n+1)', "8\n", True, False),
    "print-boolean-merge": ('local n=false;if 1>0 then n=true else n=false end;print(n)', "true\n", False, False),
    "print-boolean-false": ('local n=true;if 1<0 then n=true else n=false end;print(n,"tail",n)', "false\ttail\tfalse\n", False, False),
    "print-boolean-loop": ('local n=true;for i=1,2 do print(n);if i==1 then n=false else n=true end end;print(n)', "true\nfalse\ntrue\n", False, False),
    "print-comparisons": ('local n=3;print(n==0,n~=0,n<0,n<=0,n>0,n>=0)', "false\ttrue\tfalse\tfalse\ttrue\ttrue\n", False, False),
    "print-comparison-local": ('local n=3;local b=n>0;print(b)', "true\n", False, False),
    "print-equality-string": ('local s="a";print(s=="a",s~="b")', "true\ttrue\n", False, False),
    "print-equality-boolean": ('local b=true;print(b==true,b~=false)', "true\ttrue\n", False, False),
    "print-equality-nil": ('local n=nil;print(n==nil,n~=nil)', "true\tfalse\n", False, False),
    "print-equality-mixed": ('local s="1";local n=1;print(s==n,s~=n)', "false\ttrue\n", False, False),
    "print-equality-types": ('local n=nil;local b=false;print(n==b,n~=b,b==0,b~=0,n=="",n==0)', "false\ttrue\tfalse\ttrue\tfalse\tfalse\n", False, False),
    "print-equality-concat": ('local s="a"..2;print(s=="a2",s~="a2",s=="a")', "true\tfalse\tfalse\n", False, False),
    "print-equality-prefix": ('local s="ab";print(s=="a",s=="abc",s=="ab",s~="ab")', "false\tfalse\ttrue\tfalse\n", False, False),
    "print-equality-branch": ('local s="a";if s=="a" then s="b" else s="c" end;print(s=="b")', "true\n", False, False),
    "print-equality-loop": ('local b=false;local i=0;while b~=true do print(b==false);b=true;i=i+1 end;print(i==1)', "true\ntrue\n", False, False),
    "print-equality-nil-loop": ('local n=nil;local i=0;repeat i=i+1;print(n==nil) until i==2 or n~=nil', "true\ntrue\n", False, False),
    "print-equality-nan-types": ('local n=0/0;print(n==nil,n~=false,n=="nan")', "false\ttrue\tfalse\n", False, False),
    "print-equality-captured": ('local b=true;local function change() b=false end;change();print(b==true)', "false\n", True, False),
    "print-equality-bytes": ('local s="\\255";print(s=="\\255",s~="ÿ")', "true\ttrue\n", True, False),
    "print-equality-unicode": ('local s="é";print(s=="é",s~="e")', "true\ttrue\n", False, False),
    "print-unicode-local": ('local s="é 世界 🐈";print(s)', "é 世界 🐈\n", False, False),
    "print-unicode-args": ('local s="世界";print(s,true,nil,42)', "世界\ttrue\tnil\t42\n", False, False),
    "print-unicode-concat": ('local s="é".."世界"..42;print(s)', "é世界42\n", False, False),
    "print-unicode-normalization": ('local s="é";print(s=="e\\204\\129",s=="\\195\\169")', "false\ttrue\n", False, False),
    "print-unicode-order": ('local s="😀";print(s<"\\238\\128\\128",s>"\\238\\128\\128")', "false\ttrue\n", True, False),
    "print-unicode-long": ('local s="' + "世界🐈" * 12 + '";print(s)', "世界🐈" * 12 + "\n", False, False),
    "print-unicode-highest": ('local s="\\244\\143\\191\\191";print(s)', "\U0010ffff\n", False, False),
    "print-unicode-loop": ('local s="é";for i=1,2 do print(s);s=s.."🐈" end;print(s)', "é\né🐈\né🐈🐈\n", False, False),
    "print-unicode-branch": ('local s="é";if s=="é" then s="世界" else s="🐈" end;print(s)', "世界\n", False, False),
    "print-unicode-truth": ('local s="🐈";if s then print(s or "fallback") end;print(not s)', "🐈\nfalse\n", False, False),
    "print-nul-local": ('local s="a\\0b";print(s)', "a\0b\n", False, False),
    "print-nul-concat": ('local s="a\\0".."b";print(s,s=="a\\0b",s=="a",s=="a\\0")', "a\0b\ttrue\tfalse\tfalse\n", False, False),
    "print-unicode-overlong": ('local s="\\192\\128";print(s=="\\0",s=="\\192\\128")', "false\ttrue\n", True, False),
    "print-unicode-surrogate": ('local s="\\237\\160\\128";print(s=="�",s=="\\237\\160\\128")', "false\ttrue\n", True, False),
    "print-unicode-truncated": ('local s="\\195";print(s=="é",s=="\\195")', "false\ttrue\n", True, False),
    "print-unicode-length": ('local s="é🐈";print(#s,s=="é🐈")', "6\ttrue\n", False, False),
    "print-length-ascii": ('local s="abc";local n=#s;print(n,n+1,#"",#("xy"))', "3\t4\t0\t2\n", False, False),
    "print-length-nul": ('local s="a\\0🐈";print(#s,s)', "6\ta\0🐈\n", False, False),
    "print-length-concat": ('local s="é".."🐈";s=s.."世界";print(#s,s)', "12\té🐈世界\n", False, False),
    "print-length-branch": ('local s="é";if 1>0 then s="世界" else s="abcdef" end;print(#s,s)', "6\t世界\n", False, False),
    "print-length-branch-different": ('local s="é";if 1>0 then s="世界" else s="ab" end;print(#s,s)', "6\t世界\n", True, False),
    "print-length-logical": ('local a="é";local b="xy";print(#(a or b),#(a and b))', "2\t2\n", False, False),
    "print-length-loop-constant": ('local s="é🐈";for i=1,2 do print(#s) end;print(#s)', "6\n6\n6\n", False, False),
    "print-length-loop-changing": ('local s="é";for i=1,2 do print(#s);s=s.."🐈" end;print(#s)', "2\n6\n10\n", True, False),
    "print-length-shadow": ('local s="é";do local s="🐈";print(#s) end;print(#s)', "4\n2\n", False, False),
    "print-length-captured": ('local s="é";local function change() s="🐈" end;change();print(#s)', "4\n", True, False),
    "print-length-number-concat": ('local s="é"..42;print(#s,s)', "4\té42\n", True, False),
    "print-length-byte-units": ('local s="é";if false then s="🐈" else s="ab" end;print(#s)', "2\n", True, False),
    "print-length-invalid": ('local s="\\255";print(#s)', "1\n", True, False),
    "print-unicode-return": ('local s="é";print(s=="é");return s', "true\n", True, False),
    "print-equality-metatable": ('local mt={__eq=function() return true end};local a=setmetatable({},mt);local b=setmetatable({},mt);print(a==b,a~=b)', "true\tfalse\n", True, False),
    "print-equality-calls": ('local n=0;local function value() n=n+1;return nil end;print(value()==value(),n)', "true\t2\n", True, False),
    "print-order-string": ('local s="a";print(s<"b",s>="b")', "true\tfalse\n", True, False),
    "print-nan-comparisons": ('local n=0/0;print(n==n,n~=n,n<0,n<=0,n>0,n>=0)', "false\ttrue\tfalse\tfalse\tfalse\tfalse\n", False, False),
    "print-not": ('local n=0;print(not n,not "",not nil,not false,not true)', "false\tfalse\ttrue\ttrue\tfalse\n", False, False),
    "print-not-local": ('local n=0;local b=not n;print(b)', "false\n", False, False),
    "print-logical-not-false": ('local b=not false;print(b and "yes",b or "no")', "yes\ttrue\n", False, False),
    "print-logical-not-nil": ('local b=not nil;print(b and "yes",not b or "no")', "yes\tno\n", False, False),
    "print-logical-not-empty": ('local b=not "";print(b or "empty text is true")', "empty text is true\n", False, False),
    "print-logical-not-nan": ('local n=0/0;local b=not n;print(b or "NaN is true")', "NaN is true\n", False, False),
    "print-logical-not-number": ('local n=1;if n>0 then n=-0 else n=0 end;local b=not n;print(b or "zero is true")', "zero is true\n", False, False),
    "print-logical-not-nested": ('local b=not not 0;print(b and "zero is true")', "zero is true\n", False, False),
    "print-logical-not-unknown": ('local b=true;if 1>0 then b=false else b=true end;print(not b and "yes")', "yes\n", True, False),
    "print-logical-booleans": ('local n=3;local b=n>0 and false or true;print(b)', "true\n", False, False),
    "print-logical-numbers": ('local n=0;local v=(n or 1) and 2;print(v)', "2\n", False, False),
    "print-logical-strings": ('local n="";print(n or "fallback")', "\n", False, False),
    "print-logical-mixed": ('local n=0;print(n or "fallback")', "0\n", False, False),
    "print-logical-zero": ('local n=0;print(n or false,n and "value")', "0\tvalue\n", False, False),
    "print-logical-negative-zero": ('local n=-0;print(n or 1,n and 2)', "-0\t2\n", False, False),
    "print-logical-number-unknown": ('local n=1;if n>0 then n=-0 else n=0 end;print(n or "fallback",n and "value")', "-0\tvalue\n", False, False),
    "print-logical-nan-truth": ('local n=0/0;print((n or "fallback")~=nil)', "true\n", False, False),
    "print-logical-empty": ('local s="";print(s or false,#(s or false))', "\t0\n", False, False),
    "print-logical-nil": ('local n=nil;print(n or "世界",n and true)', "世界\tnil\n", False, False),
    "print-logical-false": ('local b=false;print(b or "fallback",b and 42)', "fallback\tfalse\n", False, False),
    "print-logical-true": ('local b=true;print(b and "世界",b or 42)', "世界\ttrue\n", False, False),
    "print-logical-length": ('local a="é";local b="🐈";print(#(a or b),#(a and b))', "2\t4\n", False, False),
    "print-logical-length-loop": ('local a="é";for i=1,2 do a=a.."🐈" end;print(#(a and "x"))', "1\n", False, False),
    "print-logical-branch-known": ('local b=true;if 1>0 then b=false else b=false end;print(b or "value")', "value\n", False, False),
    "print-logical-branch-unknown": ('local b=false;if 1>0 then b=true else b=false end;print(b and "value")', "value\n", True, False),
    "print-logical-loop-unknown": ('local b=true;for i=1,2 do print(b or "fallback");b=false end', "true\nfallback\n", True, False),
    "print-logical-length-unknown": ('local s="é";if true then s="🐈" else s="" end;print(#(s or "xy"))', "4\n", True, False),
    "print-logical-call": ('local n=0;print(n or tostring(1))', "0\n", True, False),
    "print-comparison-loop": ('local i=0;local b=false;while i<3 do b=i>0;print(b);i=i+1 end;print(b)', "false\ntrue\ntrue\ntrue\n", False, False),
    "print-block-shadow": ('local n=2;do local n=3;print(n) end;print(n)', "3\n2\n", False, False),
    "print-block-update": ('local n=2;do n=3 end;print(n)', "3\n", False, False),
    "print-conditions": ('local n=3;if not (n<2) and (n>1 or n==0) then print("yes") else print("no") end', "yes\n", False, False),
    "print-scalar-truth": ('local n=0;if n then print("zero") end;if "" then print("empty") end;if nil then print("bad") else print("nil") end', "zero\nempty\nnil\n", False, False),
    "print-no-else": ('local n=2;if n<0 then n=4 end;print(n)', "2\n", False, False),
    "print-branch-bytes": ('if true then print("a\\0b") else print("other") end', "a\0b\n", False, False),
    "print-loop": ('local n=0;for i=1,100 do n=n+i end;print(n)', "5050\n", False, False),
    "print-loop-body": ('local n=0;for i=1,3 do n=n+i;print(n) end;print(n)', "1\n3\n6\n6\n", False, False),
    "print-loop-reverse": ('local n=0;for i=3,1,-1 do n=n+i end;print(n)', "6\n", False, False),
    "print-loop-zero": ('local n=5;for i=2,1 do n=n+i end;print(n)', "5\n", False, False),
    "print-loop-assigned": ('local n=0;for i=1,3 do i=2;n=n+i end;print(n)', "6\n", False, False),
    "print-loop-nested": ('local n=0;for i=1,3 do for j=1,2 do n=n+i*j end end;print(n)', "18\n", False, False),
    "print-loop-constant": ('local n=7;for i=1,2 do print(n) end', "7\n7\n", False, False),
    "print-while": ('local i=0;local n=0;while i<3 do i=i+1;n=n+i end;print(n)', "6\n", False, False),
    "print-repeat": ('local i=0;local n=0;repeat local stop=3;i=i+1;n=n+i until i>=stop;print(n)', "6\n", False, False),
    "print-loop-string": ('local n=1;for i=1,2 do n="x" end;print(n)', "x\n", True, False),
    "print-loop-coercion": ('local n=1;for i=1,2 do if i==1 then n="3" else n=n+1 end end;print(n)', "4\n", True, False),
    "print-loop-break": ('local i=0;local n=1;while i<2 do i=i+1;n="3";if i==1 then break end;n=4 end;print(n+1)', "4\n", True, False),
    "print-loop-backedge": ('local i=0;local n=1;repeat print(n);i=i+1;n=n+1 until i==3;print(n)', "1\n2\n3\n4\n", False, False),
    "print-loop-restored-type": ('local n=1;for i=1,2 do print(n);n="x";print(n);n=2 end;print(n)', "1\nx\n2\nx\n2\n", False, False),
    "loop": ("local s=0; for i=1,100 do s=s+i end; return s", "", False, False),
    "numeric-truth": ('local n=0;if n then return 42 else return 7 end', "", False, False),
    "numeric-nan-truth": ('local n=0/0;if n then return 42 else return 7 end', "", False, False),
    "nested-loop": ("local s=0; for i=1,3 do for j=1,2 do s=s+i*j end end; return s", "", False, False),
    "reverse-loop": ("local s=0; for i=3,1,-1 do s=s+i end; return s", "", False, False),
    "zero-loop": ("local s=5; for i=2,1 do s=s+i end; return s", "", False, False),
    "assigned-loop": ("local s=0; for i=1,3 do i=2;s=s+i end; return s", "", False, False),
    "loop-string": ('local s=0; for i=1,2 do s="x" end; return s', "", False, False),
    "scalar-branch": ('local s=3; if s>2 then s="large" else s="small" end; return s', "", False, False),
    "branch-number-merge": ('local n="0";if true then n=2 else n=3 end;return n+1', "", False, False),
    "branch-mixed-merge": ('local n=1;if n==1 then n="7" else n=2 end;return n+1', "", False, False),
    "branch-nested-merge": ('local n="0";if false then n=2 elseif false then n=3 else n=4 end;return n+1', "", False, False),
    "scalar-retype": ('local n=3;local before=n+1;n="4";return before+n', "", False, False),
    "block-number": ('local n="2";do n=3 end;return n+1', "", False, False),
    "block-coercion": ('local n=1;do n="3" end;return n+1', "", False, False),
    "block-shadow": ('local n=2;do local n="3";n="x" end;return n+1', "", False, False),
    "parallel-coercion": ('local a,b=1,"2";a,b=b,a;return a+b', "", False, False),
    "backward-coercion": ('local n=1;local i=0;::again:: i=i+1;local before=n+1;n="3";if i<2 then goto again end;return before', "", False, False),
    "scalar-while": ('local i=0; local s="x"; while i<2 do i=i+1;s="done" end; return s', "", False, False),
    "scalar-repeat": ('local s="start"; repeat s="done" until true; return s', "", False, False),
    "scalar-do": ('local s="before"; do s="after" end; return s', "", False, False),
    "loop-coercion": ('local n=1; for i=1,2 do if i==1 then n="3" else n=n+1 end end; return n', "", False, False),
    "while-coercion": ('local i=0;local s=1;while i<2 do i=i+1;if i==1 then s="3" else s=s+1 end end;return s', "", False, False),
    "branch-coercion": ('local s="2";if false then s=3 end;return s+1', "", False, False),
    "goto-coercion": ('local s="2";goto after;s=3;::after:: return s+1', "", False, False),
    "break-coercion": ('local i=0;local n=1;while i<2 do i=i+1;n="3";if i==1 then break end;n=4 end;return n+1', "", False, False),
    "loop-table": ('local s=0; for i=1,2 do s={score=i} end; return s', "", False, False),
    "table-string": ('local t={name="native", 6, 7}; return t.name .. t[1]*t[2]', "", False, False),
    "method": ('print(("native"):upper(), ("abc"):sub(2))', "NATIVE\tbc\n", True, False),
    "closure": ('local n=40; local function f(x) n=n+x; return n end; print(f(2),f(3))', "42\t45\n", True, False),
    "varargs": ('local function f(...) return ... end; print(f(1,nil,3))', "1\tnil\t3\n", True, False),
    "unused-varargs": ('local function f(...) return 42 end; print(f(1,nil,3))', "42\n", True, False),
    "nested-varargs": ('local function f(...) local function g(...) return ... end; return g(42) end; print(f(1,2))', "42\n", True, False),
    "math": ('print(math.abs(-42))', "42\n", True, True),
    "global-base": ('_G.print(_G.type(42))', "number\n", True, False),
    "global-math": ('print(_G.math.abs(-42))', "42\n", True, True),
    "global-string": ('print(_G.string.upper("native"))', "NATIVE\n", True, False),
    "global-table": ('print(_G.table.concat({"a","b"}))', "ab\n", True, False),
    "global-nested": ('local function f() return _G.table.concat({"a","b"}) end;print(f())', "ab\n", True, False),
    "global-alias": ('local g=_G;print(type(g.math),type(g.coroutine),type(g.debug))', "table\ttable\ttable\n", True, True),
    "global-indirect": ('print(type(_G._G.math),type(_G._G.coroutine))', "table\ttable\n", True, True),
    "global-rebind": ('_G={print=print};_G.print("kept")', "kept\n", True, True),
    "global-environment": ('local g=_G.getfenv();print(type(g.coroutine),type(g.math))', "table\ttable\n", True, True),
    "global-metatable": ('print(_G.type(_G.getmetatable("")),_G.type(_G.string.gsub))', "table\tfunction\n", True, False),
    "global-returned": ('return function() return _G.math end', "", True, True),
    "dynamic": ('local k="ma".."th"; print(_G[k].abs(-42), type(_G.string), type(_G.print))', "42\ttable\tfunction\n", True, True),
    "environment": ('local g=getfenv(); print(g.math.abs(-42), g.string.upper("native"))', "42\tNATIVE\n", True, True),
    "errors": ('local ok,e=pcall(function() return (nil).missing end); print(ok,type(e))', "false\tstring\n", True, False),
    "shadow": ('local math={abs=function() return 17 end}; print(math.abs(-42))', "17\n", True, False),
    "missing": ('print(type(_G["absent_global"]), type(_G.math.abs))', "nil\tfunction\n", True, True),
    "deleted": ('local e=getfenv(); e.math=nil; local f=function() return math end; print(type(f()))', "nil\n", True, True),
}

C_LIBRARY = r'''
#include <zx.h>
static zx_value answer(zx_value x) { return zxv_number(42); }
static zx_value unused(zx_value x) {
  zxv_print(zxv_string("unreachable callback"));
  return x;
}
static zx_value unused_bound(zx_value context, zx_value args) {
  zxv_print(zxv_string("unreachable bound callback"));
  return context;
}
static zx_value factory(void) {
  zxv_print(zxv_number(1));
  return zxv_callback(unused);
}
static void zx_module_init(void) {
  zxv_export("effect", factory());
  zxv_export("answer", zxv_callback(answer));
  zxv_export("unused", zxv_bind(unused_bound, zxv_undefined()));
  zxv_print(zxv_number(2));
}
'''


def run(*command, timeout=300):
    return subprocess.check_output([str(x) for x in command], cwd=ROOT, env=ENV, timeout=timeout)


def check(name, source, expected, base=None, math=None):
    image = ROOT / "build" / f"lua-reachability-{name}.zx"
    native = image.with_suffix(".native")
    run(COMPILER, "build", source, "-o", image)
    run(ROOT / "spec/zx-spec/build/zx01-check", image)
    graph = json.loads(run(COMPILER, "inspect", image, "--graph"))["graph"]
    names = {fn["name"] for fn in graph["functions"]}
    if name == "constant":
        assert not {"table_entry", "pack_entry"} & names, names
    if name == "table-string":
        assert "string_install" not in names, names
    if name in ("global-base", "global-math", "global-string", "global-table", "global-nested", "missing"):
        assert not any(module['identity'].endswith('/lua/' + source)
                       for module in graph['modules']
                       for source in ('io.c', 'os.c', 'debug.c', 'package.c')), name
        assert not {"string_gsub", "string_format", "table_sort"} & names, (name, names)
    if name == "global-metatable":
        assert "string_gsub" in names, names
    if name in ("global-alias", "global-indirect", "global-rebind", "global-environment", "global-returned"):
        assert any(module['identity'].endswith('/lua/io.c')
                   for module in graph['modules']), name
    if name in ("loop", "nested-loop", "reverse-loop", "zero-loop", "assigned-loop", "scalar-while",
                "scalar-branch", "branch-number-merge", "branch-nested-merge", "block-number", "block-shadow",
                "print-branches", "print-same-merge", "print-block-shadow", "print-block-update", "print-conditions",
                "print-boolean-merge", "print-boolean-false", "print-boolean-loop",
                "print-not", "print-logical-booleans", "print-logical-strings", "print-comparison-loop",
                "numeric-truth", "numeric-nan-truth", "print-scalar-truth", "print-comparison-local", "print-not-local"):
        assert not any(module['identity'].startswith('package://ziran/lua/')
                       for module in graph['modules']), (name, names)
        assert image.stat().st_size < 1024, (name, image.stat().st_size)
    if name in ("print-comparisons", "print-nan-comparisons",
                "print-equality-string", "print-equality-boolean", "print-equality-nil",
                "print-equality-mixed", "print-equality-types", "print-equality-concat",
                "print-equality-prefix", "print-equality-branch", "print-equality-loop",
                "print-equality-nil-loop", "print-equality-nan-types",
                "print-equality-unicode", "print-unicode-local", "print-unicode-args",
                "print-unicode-concat", "print-unicode-normalization", "print-unicode-long",
                "print-unicode-highest", "print-unicode-loop", "print-unicode-branch",
                "print-unicode-truth", "print-nul-local", "print-nul-concat", "print-branch-bytes"):
        assert not any(module['identity'].startswith('package://ziran/lua/')
                       for module in graph['modules']), (name, names)
        assert image.stat().st_size < 2048, (name, image.stat().st_size)
    if name == "print-loop-constant":
        assert image.stat().st_size < 1024, (name, image.stat().st_size)
    if name in ("print-loop", "print-loop-body", "print-loop-reverse", "print-loop-zero",
                "print-loop-assigned", "print-loop-nested", "print-loop-constant", "print-while",
                "print-repeat", "print-loop-backedge", "print-loop-restored-type"):
        assert not any(module['identity'].endswith('/lua/base.c')
                       for module in graph['modules']), (name, names)
        assert image.stat().st_size < 12000, (name, image.stat().st_size)
    if name in ("print-number-merge", "print-nested-merge", "print-signed-zero", "print-no-else", "print-logical-numbers", "print-logical-number-unknown"):
        assert not any(module['identity'].endswith('/lua/base.c')
                       for module in graph['modules']), (name, names)
        assert image.stat().st_size < 12000, (name, image.stat().st_size)
    if name in ("loop-string", "scalar-branch", "scalar-while", "scalar-repeat", "scalar-do"):
        assert "foreign_table" not in names, (name, names)
    if name == "loop-table":
        assert {"foreign_table", "foreign_get"} <= names, names
    if name == "c-module":
        assert "unused_bound" not in names and {"answer", "factory", "unused"} <= names, names
    if base is not None:
        assert ("base_globals_entry" in names) == base, (name, sorted(names))
    if math is not None:
        assert ("math_open" in names) == math, (name, sorted(names))
    if name.startswith("print") and base is False:
        chunks = [fn for fn in graph['functions'] if fn['name'] == 'main chunk']
        assert len(chunks) == 1 and chunks[0]['captures'] == 0, (name, chunks)
        assert not any(op['op'] in ('capture', 'closure')
                       for block in chunks[0]['blocks'] for op in block['instructions']), name
        if name == 'print-unicode-local':
            assert any(op['op'] == 'debug.scope'
                       for block in chunks[0]['blocks'] for op in block['instructions']), name
        if (name == 'print-unicode-length' or name.startswith('print-length-') or
                (name.startswith('print-logical-') and name != 'print-logical-number-unknown')):
            assert image.stat().st_size < 2048, (name, image.stat().st_size)
            assert not any(module['identity'].startswith('package://ziran/lua/')
                           for module in graph['modules']), (name, graph['modules'])
    assert image.read_bytes()[:4] == b"ZX01"
    actual = run(RUNNER, image).decode()
    assert actual == expected, (name, repr(actual), repr(expected))
    returned = {"constant": ("number", "42"), "constant-string": ("string", "answer"), "loop": ("number", "5050"),
                "numeric-truth": ("number", "42"), "numeric-nan-truth": ("number", "42"),
                "nested-loop": ("number", "18"), "reverse-loop": ("number", "6"),
                "zero-loop": ("number", "5"), "assigned-loop": ("number", "6"),
                "loop-string": ("string", "x"),
                "scalar-branch": ("string", "large"), "scalar-while": ("string", "done"),
                "branch-number-merge": ("number", "3"), "branch-mixed-merge": ("number", "8"),
                "branch-nested-merge": ("number", "5"), "scalar-retype": ("number", "8"),
                "block-number": ("number", "4"), "block-coercion": ("number", "4"),
                "block-shadow": ("number", "3"), "parallel-coercion": ("number", "3"),
                "backward-coercion": ("number", "4"),
                "scalar-repeat": ("string", "done"), "scalar-do": ("string", "after"),
                "loop-coercion": ("number", "4"), "while-coercion": ("number", "4"),
                "branch-coercion": ("number", "3"), "goto-coercion": ("number", "3"),
                "break-coercion": ("number", "4"),
                "loop-table": ("table-score", "2"),
                "table-string": ("string", "native42")}
    if name in returned:
        run(ROOT / "build/lua-reachability-values", image, *returned[name])
        library = image.with_suffix(".so")
        run(COMPILER, "build", image, "--target", "aot", "-o", library)
        run(ROOT / "build/lua-reachability-values", image, *returned[name], library)
    run(COMPILER, "build", image, "--target", "native", "-o", native)
    assert run(native, timeout=30).decode() == expected, name
    host = sum(op["op"] == "native" for fn in graph["functions"]
               for block in fn["blocks"] for op in block["instructions"])
    print(f"PASS {name}: {image.stat().st_size} bytes, {len(gzip.compress(image.read_bytes(), mtime=0))} gzip bytes, "
          f"{len(graph['functions'])} functions, {host} NATIVE ops; saved/native", flush=True)
    return image.stat().st_size


def check_sibling_imports(work):
    # The consumer receives a table indirectly. It can precede the C library
    # supplying Lua field access, even though the caller runs after both.
    (work / "value.lua").write_text('return {score=40}\n')
    (work / "consumer.ts").write_text(
        'const rules: any = {points: 2};\n'
        'const points = rules.points;\n'
        'export function update(t: any) {\n'
        '  if ("score" in t) t.score = t.score + points;\n'
        '  return t.score;\n'
        '}\n')
    consumer = 'import {update} from "./consumer";\n'
    value = 'import table from "./value.lua";\n'
    bridge = work / "sibling.ts"
    for name, imports in [("consumer-first", consumer + value), ("lua-first", value + consumer)]:
        bridge.write_text(imports + 'import {print} from "ziran";\n'
                          'export function main() { print(update(table), table.score, update({score: 5})); }\n')
        check(name, bridge, "42 42 7\n")


def check_resolved_import():
    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
        work = Path(directory)
        (work / "value.lua").write_text('return {value=42}\n')
        source = work / "main.lua"
        source.write_text('local t=require("./value.lua"); print(t.value)\n')
        check("resolved-require", source, "42\n", True, False)
        graph = json.loads(run(COMPILER, "inspect", ROOT / "build/lua-reachability-resolved-require.zx", "--graph"))["graph"]
        names = {fn["name"] for fn in graph["functions"]}
        assert not {"package_open", "package_require", "string_gsub"} & names, names


def check_host_environment(work):
    # Native open/run entry points receive the whole environment, even when
    # Lua itself only reads fixed fields. Encoding checks this boundary
    # without starting the host's display or event loop.
    source = work / "host.lua"
    source.write_text('local host=love; _G.print(_G.type(host))\n')
    image = ROOT / "build/lua-reachability-global-host.zx"
    run(COMPILER, "build", source, "-o", image)
    run(ROOT / "spec/zx-spec/build/zx01-check", image)
    graph = json.loads(run(COMPILER, "inspect", image, "--graph"))["graph"]
    names = {fn["name"] for fn in graph["functions"]}
    assert {"string_gsub", "table_sort", "math_open"} <= names, names
    assert any(module['identity'].endswith('/lua/io.c')
               for module in graph['modules']), graph['modules']
    print(f"PASS global-host: {image.stat().st_size} bytes; host environment retained, "
          "independent ZX01 verifier (not executed)", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--case', action='append', choices=CASES)
    args = parser.parse_args()
    # A native sidecar uses the desktop fiber and memory ABI. The portable
    # archive deliberately omits those entry points.
    sources = run("make", "-s", "-j1", "--no-print-directory",
                  "--eval=lua-probe-sources:;@echo $(ZX_CORE) $(ZX_JSON_HOST) $(ZX_POSIX_HOST)",
                  "lua-probe-sources").decode().split()
    run("make", "-s", "-j1", "build/zx-core")
    run(os.environ.get("CC", "cc"), "-std=gnu11", "-O1", "-Isrc",
        "tests/compiler/lua_reachability.c", "src/zx/execute.c", *sources,
        "-Wl,--export-dynamic", "-lm", "-ldl", "-o", ROOT / "build/lua-reachability-values")
    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
        work = Path(directory)
        sizes = {}
        for name, (text, expected, base, math) in CASES.items():
            if args.case and name not in args.case:
                continue
            source = work / "main.lua"
            source.write_text(text + "\n")
            sizes[name] = check(name, source, expected, base, math)
        if args.case:
            return
        # The same program, so everything but the table of source lines is the same.
        assert without_lines((ROOT / "build/lua-reachability-global-literal.zx").read_bytes()) == \
               without_lines((ROOT / "build/lua-reachability-literal-print.zx").read_bytes())
        check_host_environment(work)
        assert sizes["constant"] < sizes["dynamic"] / 2, sizes
        assert sizes["loop"] < sizes["dynamic"] / 2, sizes

        # An imported module keeps its shared environment, return value and
        # startup writes, even when its own body does not name math.
        (work / "value.lua").write_text('marker=(marker or 0)+1; return {value=42}\n')
        source.write_text('local t=require("./value.lua"); print(t.value,marker,_G.math.abs(-3))\n')
        check("module", source, "42\t1\t3\n", True, True)
        (work / "conf.lua").write_text('marker=42; math.abs=function() return 17 end\n')
        source.write_text('print(marker,math.abs(-42))\n')
        check("startup", source, "42\t17\n", True, True)
        # A startup chunk can replace even the print of an otherwise closed
        # scalar root. Keep the environment and call its replacement.
        (work / "conf.lua").write_text(
            'local original=print;print=function(...) original("changed",...) end\n')
        source.write_text('print("plain text")\n')
        check("startup-literal", source, "changed\tplain text\n", True)
        source.write_text('local s="世界";print(s)\n')
        check("startup-scalar", source, "changed\t世界\n", True)
        (work / "conf.lua").unlink()

        # Values and captured state cross the Lua/TS module boundary.
        (work / "value.lua").write_text('local n=40; return function(x) n=n+x; return n end\n')
        bridge = work / "main.ts"
        bridge.write_text('import f from "./value.lua"; import {print} from "ziran"; '
                          'export function main() { print(f(2), f(3)); }\n')
        check("returned-closure", bridge, "42 45\n")
        check_sibling_imports(work)
        (work / "library.c").write_text(C_LIBRARY)
        bridge.write_text('import {answer} from "./library.c"; import {print} from "ziran"; '
                          'export function main() { print(answer(null)); }\n')
        check("c-module", bridge, "1\n2\n42\n")
        # Literal library fields retain their callbacks without unrelated members.
        source.write_text('print(string.upper("native"), table.concat({"a","b"}))\n')
        check("members", source, "NATIVE\tab\n")
        graph = json.loads(run(COMPILER, "inspect", ROOT / "build/lua-reachability-members.zx", "--graph"))["graph"]
        names = {fn["name"] for fn in graph["functions"]}
        assert {"string_upper", "table_concat"} <= names, names
        assert not {"string_gsub", "string_format", "table_sort"} & names, names
        # Aliasing and computed method names expose the full family.
        source.write_text('local t=table; local s=string; local k="upper"; print(s[k]("native"),t.concat({"a","b"}))\n')
        check("member-alias", source, "NATIVE\tab\n")
        # Later chunks must not restore a member deleted by earlier code.
        (work / "value.lua").write_text('string.upper=nil; return 42\n')
        source.write_text('local x=require("./value.lua"); print(type(string.upper),x)\n')
        check("member-deleted", source, "nil\t42\n")
        # Existing source examples exercise the same linker through real
        # module consumers rather than generated size-only programs.
        check("lua-total", ROOT / "examples/lua-total/main.lua", "sum: 10\ncount: 2\n")
        check("core-math", ROOT / "examples/core/math/main.lua", "60\n40\n20\n")
    # A frontend-neutral UI consumer only needs encoding and verification;
    # no desktop or renderer is opened by this headless linker check.
    image = ROOT / "build/lua-reachability-hello.zx"
    run(COMPILER, "build", ROOT / "examples/hello-window/main.tsx", "-o", image)
    run(ROOT / "spec/zx-spec/build/zx01-check", image)
    graph = json.loads(run(COMPILER, "inspect", image, "--graph"))["graph"]
    assert not any(fn["name"] == "math_open" for fn in graph["functions"])
    print(f"PASS hello-window: {image.stat().st_size} bytes, "
          f"{len(gzip.compress(image.read_bytes(), mtime=0))} gzip bytes, "
          f"{len(graph['functions'])} functions; independent ZX01 verifier", flush=True)
    check_resolved_import()
    print("PASS Lua reachability and observable bootstrap behavior")


if __name__ == "__main__":
    main()
