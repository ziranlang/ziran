"""Check frame-local callback identity, root growth and nested UI scopes."""

import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE = r'''
#include "zx/ui/internal.h"
#include <assert.h>
#include <stdlib.h>

ZxUiState zx_ui;
static ZxRuntime runtime;
static ZxHeap functions[700];
static int calls;

_Noreturn void zx_error(const char *message, ...) { abort(); }

ZxValue zx_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  assert(r == &runtime && fn.type == ZX_FUNCTION && !args && !n);
  return (ZxValue){.type = ZX_NUMBER, .number = ++calls};
}

static double read_binding(int i) {
  ZxValue fn = {.type = ZX_FUNCTION, .heap = &functions[i]};
  return zx_ui_evaluate(fn).number;
}

int main(void) {
  ZxRoots parent = {0};
  runtime.roots = &parent;
  zx_ui.runtime = &runtime;
  for (int frame = 0; frame < 2; frame++) {
    int start = calls;
    zx_ui_evaluations_open();
    for (int i = 0; i < 150; i++) {
      assert(read_binding(i) == start + i + 1);
      assert(read_binding(i) == start + i + 1);
    }
    for (int sibling = 0; sibling < 2; sibling++) {
      size_t previous = zx_ui_evaluations_enter();
      int inner = calls;
      for (int i = 0; i < 700; i++) {
        assert(read_binding(i) == inner + i + 1);
      }
      assert(runtime.roots->count == 1700);
      for (int i = 699; i >= 0; i--) {
        assert(read_binding(i) == inner + i + 1);
      }
      zx_ui_evaluations_leave(previous);
      assert(runtime.roots->count == 300);
      for (int i = 149; i >= 0; i--) {
        assert(read_binding(i) == start + i + 1);
      }
    }
    assert(calls == start + 1550);
    zx_ui_evaluations_close();
    assert(runtime.roots == &parent);
    assert(read_binding(0) == start + 1551);
    assert(read_binding(0) == start + 1552);
  }
}
'''

with tempfile.TemporaryDirectory() as directory:
    exe = Path(directory) / 'evaluation-cache'
    source = Path(directory) / 'probe.c'
    source.write_text(SOURCE)
    subprocess.run(
        ['tests/standalone-cc', '-std=gnu11', '-O2', '-Isrc', '-ffunction-sections',
         '-fdata-sections', '-Wl,--gc-sections', 'src/zx/ui/properties.c',
         source, '-o', exe],
        cwd=ROOT, check=True,
    )
    subprocess.run([exe], check=True)
