"""GCC, Clang and TCC builds of the compiler write the same images as the current one.
C leaves some choices open, such as the order of a call's arguments and the sign of a
NaN, and the compilers choose differently."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROGRAMS = """examples/react/main.tsx examples/gdx/main.tsx examples/gdx/Catch.java
examples/core/unicode/main.ts examples/python-libs/main.c
tests/coverage/python/programs/abc_properties.py""".split()
PROGRAMS += [f"examples/module-libraries/entries/javascript_object/main.{kind}"
             for kind in ("c", "js", "lua", "py", "ts")]


def main():
    environment = dict(os.environ, ZIRAN_ROOT=str(ROOT))
    with tempfile.TemporaryDirectory(prefix="ziran-hosts-") as scratch:
        compilers = {"current": Path(os.environ.get("ZIRAN_COMPILER", ROOT / "build/ziran-compile"))}
        for cc in ("gcc", os.environ.get("ZIRAN_CLANG") or "clang", ROOT / "tools/tcc.sh"):
            folder = Path(scratch) / Path(cc).name
            compilers[cc] = folder / "ziran-compile"
            subprocess.run(["make", "-s", "-j4", "FTLC=0", "TCC=0", f"CC={cc}", f"BUILD_DIR={folder}",
                            compilers[cc]], cwd=ROOT, check=True, stderr=subprocess.DEVNULL)
        for program in PROGRAMS:
            images = {}
            for name, compiler in compilers.items():
                image = Path(scratch) / "image.zx"
                subprocess.run([compiler, "build", program, "-o", image], cwd=ROOT, check=True,
                               env=environment, stdout=subprocess.DEVNULL)
                images[name] = image.read_bytes()
            different = [name for name, data in images.items() if data != images["current"]]
            assert not different, f"{program}: other image from the compiler built by {different}"
    print(f"PASS {len(PROGRAMS)} programs give one image from {len(compilers)} builds of the compiler")


if __name__ == "__main__":
    main()
