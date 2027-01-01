#!/usr/bin/env python3
"""`ziran install` and `ziran update` clear what older versions kept for all projects, except what one still uses.
`ziran clean` empties the build folder."""
from hashlib import sha256
import os
from pathlib import Path
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
DAY = 24 * 60 * 60


def main():
    with tempfile.TemporaryDirectory(prefix="ziran-old-cache-") as scratch:
        folder = Path(scratch).resolve()
        cache, data, app = folder / "cache/ziran", folder / "data", folder / "app"
        app.mkdir()
        (app / "ziran.toml").write_text("[dependencies]\n")
        environment = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=str(cache.parent),
                           XDG_DATA_HOME=str(data))

        def put(name, days, base=cache):
            """A file that was last read or written DAYS ago, with its folders."""
            path = base / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(name)
            then = time.time() - days * DAY
            os.utime(path, (then, then))
            while (path := path.parent) != folder:
                os.utime(path, (then, then))

        def ziran(command):
            done = subprocess.run([ROOT / "build/ziran-compile", command], cwd=app, env=environment,
                                  capture_output=True, text=True)
            assert done.returncode == 0, done.stderr
            return done.stderr

        def left(base=cache):
            return sorted(str(path.relative_to(base)) for path in base.rglob("*") if path.is_file())

        own = f"projects/{sha256(os.fsencode(app)).hexdigest()}"
        put(f"{own}/packages/1/a.zx", 0)
        put("projects/gone/packages/1/a.zx", 20)
        put("projects/used/packages/1/a.zx", 10)
        put("projects/used/packages/2/a.zx", 1)
        time.sleep(0.01)
        put("projects/used/packages/3/a.zx", 5)
        put("native/old.code", 3)
        put("native/new.code", 1)
        put("web-hosts/old/index.js", 3)
        put("web-hosts/used/index.js", 1)
        put("tcc/1/bin/tcc", 20)
        put("first/1", 10)
        put("pictures/cat.png", 90)  # Of an app.
        put("ziran/apps/verified/old", 3, data)
        put("ziran/apps/verified/new", 1, data)
        put("ziran/apps/other", 90, data)
        assert "older Ziran versions" in ziran("update")
        assert left() == [".cleaned", "first/1", "native/new.code", "pictures/cat.png",
                          "projects/used/packages/2/a.zx", "projects/used/packages/3/a.zx",
                          "web-hosts/used/index.js"], left()
        assert left(data) == ["ziran/apps/other", "ziran/apps/verified/new"], left(data)

        # Once a day is enough.
        put("native/old.code", 3)
        assert not ziran("install")
        assert "native/old.code" in left()

        # When no version uses it any more, only the files of the app stay.
        for name in left():
            put(name, 90)
        ziran("install")
        assert left() == ["pictures/cat.png"], left()
        assert [path.name for path in cache.iterdir()] == ["pictures"]
        assert not ziran("install")

        (app / "build/parts").mkdir(parents=True)
        ziran("clean")
        assert not (app / "build").exists()
    print("PASS an install clears what older versions left")


if __name__ == "__main__":
    main()
