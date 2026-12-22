#!/usr/bin/env python3
"""Header helper call chains share code while unit state and closures stay distinct."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]

HEADER = r'''
#include <zx.h>
#ifndef OFFSET
#define OFFSET 0
#endif
static int state;
static double leaf(double x) {
  for (int i = 0; i < 10; i++) {
    if (i % 2) x -= i;
    else x += i;
  }
  return x + OFFSET;
}
static double helper(double x) { return leaf(x) * 2; }
static double stateful(double x) { return leaf(x) + ++state; }
static zx_value pure(zx_value x) { return zxv_number(helper(zxv_as_number(x))); }
static zx_value mutate(zx_value x) { return zxv_number(stateful(zxv_as_number(x))); }
static zx_value shared(zx_value x) {
  return zxv_call1(zx_import("./common.c", "next"), x);
}
static void zx_module_init(void) {
  zxv_export("pure", zxv_callback(pure));
  zxv_export("mutate", zxv_callback(mutate));
  zxv_export("shared", zxv_callback(shared));
}
'''


def main():
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_BUILD_JOBS="1")

    def run(*args):
        return subprocess.check_output([str(x) for x in args], cwd=ROOT, env=env, timeout=90)

    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
        work = Path(directory)
        (work / "shared.h").write_text(HEADER)
        (work / "common.c").write_text('#include <zx.h>\nstatic int counter;\n'
                                      'static zx_value next(zx_value x){'
                                      'return zxv_number(zxv_as_number(x)+ ++counter);}\n'
                                      'static void zx_module_init(void){'
                                      'zxv_export("next",zxv_callback(next));}\n')
        for name in ("a", "b"):
            (work / (name + ".c")).write_text('#include "shared.h"\n')
        (work / "c.c").write_text('#define OFFSET 1\n#include "shared.h"\n')
        source = work / "main.ts"
        source.write_text('import {pure as a,mutate as ma,shared as sa} from "./a.c";\n'
                          'import {pure as c} from "./c.c";\n'
                          'import {pure as b,mutate as mb,shared as sb} from "./b.c";\n'
                          'import {print} from "ziran";\n'
                          'export function main(){print(a(42),b(42),c(42),a===b,a===c);'
                          'print(ma(42),ma(42),mb(42));print(sa(42),sb(42),sa===sb);}\n')
        image = ROOT / "build/helper-sharing.zx"
        run(ROOT / "build/ziran-compile", "encode", source, "--sdk-from", ROOT, "-o", image)
        run(ROOT / "spec/zx-spec/build/zx01-check", image)
        assert run(ROOT / "build/ziran-run", image) == b"74 74 76 false false\n38 39 38\n43 44 false\n"
        graph = json.loads(run(ROOT / "build/ziran-compile", "inspect", image, "--graph"))["graph"]
        names = [function["name"] for function in graph["functions"]]
        assert names.count("leaf") == 2, names
        assert names.count("helper") == 2, names
        assert names.count("stateful") == 2, names
        assert names.count("shared") == 1, names
    print("PASS shared helper chain; distinct unit state and function identity")


if __name__ == "__main__":
    main()
