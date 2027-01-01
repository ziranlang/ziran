#!/usr/bin/env python3
"""`import "./file.c"` runs the C file, as it runs a TypeScript file, also when the
program uses none of its names."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = os.environ.get('ZIRAN_COMPILE', str(ROOT / 'build/ziran-compile'))
RUNNER = os.environ.get('ZIRAN_RUN', str(ROOT / 'build/ziran-run'))
PRINT = 'import { print } from "ziran"; export function main() { print(typeof shared.late); }\n'
SOURCES = {
    'state.c': '#include <zx.h>\n'
               'static void zx_module_init(void) { zxv_export("shared", zxv_object()); }\n',
    'late.c': '#include <zx.h>\n'
              'static void zx_module_init(void) {\n'
              '  zxv_type_source("export interface Late { n: number } ");\n'
              '  zx_value shared = zxv_import("./state.c", "shared");\n'
              '  zxv_set(shared, zxv_string("late"), zxv_record("n", zxv_number(7)));\n'
              '}\n',
    'between.ts': 'import "./late.c";\n',
    'direct.ts': 'import { shared } from "./state.c"; import "./late.c"; ' + PRINT,
    'through.ts': 'import { shared } from "./state.c"; import "./between"; ' + PRINT,
    'types.ts': 'import { shared } from "./state.c"; import type { Late } from "./late.c"; '
                'export type Used = Late; ' + PRINT,
}
WANTED = {'direct.ts': 'object', 'through.ts': 'object', 'types.ts': 'undefined'}

with tempfile.TemporaryDirectory(prefix='ziran-effect-imports-') as directory:
    work = Path(directory)
    for name, text in SOURCES.items():
        (work / name).write_text(text.replace('typeof shared.late', 'typeof (shared as any).late'))
    for name, wanted in WANTED.items():
        image = work / (name + '.zx')
        subprocess.run([COMPILER, 'build', work / name, '-o', image], check=True, timeout=60,
                       env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), stdout=subprocess.DEVNULL)
        said = subprocess.check_output([RUNNER, image], text=True, timeout=60).strip()
        assert said == wanted, (name, said, wanted)
print('PASS imports for an effect: direct, through another file, and not for types')
