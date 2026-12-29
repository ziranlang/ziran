# Pillow pixel operations

From the checkout root with current `build/ziran-compile` and `build/ziran-run`, run

```sh
python3 -P tests/coverage/pillow/run.py
python3 -P tests/coverage/pillow/run.py --inventory
```

The reference requires CPython 3.13.5 and Pillow 13.0.0. `run.py` verifies the
installed `PIL/Image.py` SHA-256. This identifies the Python source, not the
binary extension or wheel. The first command runs `../python/programs/pillow_pixels.py`
and `colors.py` under CPython, then independently compiles each Python and C
caller to a temporary ZX image.
C imports `Image` from `modules/pillow/pil.c` and inspects protected exceptions.
The comparison checks values and byte order, without claiming Python object
identity, native execution, or compatibility with Pillow's C extension ABI.

The second command prints every non-underscore name on `PIL.Image` and
`PIL.Image.Image`, including imports, constants and inherited members. Other
Pillow modules and instance-only attributes are outside this scope. `CASES`
assigns each output line to one member. A member passes only if all assigned
observations match on both callers. Dedicated observations check mode, width,
height and size across multiple images, including an empty one. Compilation, process and output shape errors abort the
check. No other frontend or package-level import gets credit.

The Python suite discovers `pillow_pixels.py` under its existing `package.PIL`
target. Its isolated Python installation may use another Pillow version. That
package check gives no individual API credit. The separate color regressions
require ziran/pillow commit `1dc099659d59e51fa25658b4a7ed3121b0bc6f2d` or its
fixes for scalar clipping, packed LA alpha and tuple validation. The standalone
check always exercises the current module, including on older pins.

For shared member coverage, register `pillow` in the inventory schema and suite list,
include the inventory output in refresh, and adapt `CASES` to per-case results
using the shared frozen compiler, runner and module tree. Resolve the C import
relative to that tree. Preserve missing observations as failures and unmeasured
names as untested. This standalone command writes no shared report.
