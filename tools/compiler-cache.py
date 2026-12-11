"""Build the compiler's private static library incrementally outside the checkout."""

import concurrent.futures
import fcntl
import hashlib
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile
import time


def checksum(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def build(cache, output, cc, sources):
    cache.mkdir(parents=True, exist_ok=True)
    # Several editors and checks can notice the same source change at once.
    with (cache / "lock").open("a") as lock, tempfile.TemporaryDirectory(dir=cache) as tmp:
        fcntl.flock(lock, fcntl.LOCK_EX)
        started = time.time_ns()
        archive = cache / "compiler.a"
        manifest = cache / "compiler.json"
        tool = Path(shutil.which(cc[0]) or cc[0]).resolve()
        config = [cc, str(tool), tool.stat().st_mtime_ns, sources]
        previous = json.loads(manifest.read_text()) if manifest.exists() else {}
        reusable = (
            previous.get("config") == config
            and archive.exists()
            and previous["digest"] == checksum(archive)
        )
        units = previous["units"] if reusable else {}
        hashes = {}

        def digest(file):
            if file not in hashes:
                path = Path(file)
                hashes[file] = checksum(path) if path.is_file() else None
            return hashes[file]

        def changed(file):
            return file not in units or any(
                digest(dep) != value for dep, value in units[file].items()
            )

        def compile_unit(file):
            obj = Path(tmp) / (file.replace("/", "-") + ".o")
            depfile = obj.with_suffix(".d")
            subprocess.run(
                [*cc, "-MD", "-MF", depfile, "-MT", "unit", "-c", file, "-o", obj],
                check=True,
            )
            rule = depfile.read_text().replace("\\\n", " ")
            return file, obj, shlex.split(rule.split(":", 1)[1])

        dirty = [file for file in sources if changed(file)]
        if dirty:
            with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
                compiled = list(pool.map(compile_unit, dirty))
            library = Path(tmp) / "compiler.a"
            if reusable:
                shutil.copyfile(archive, library)
            subprocess.run(["ar", "rcs", library, *(obj for _, obj, _ in compiled)], check=True)
            for file, _, deps in compiled:
                # An edit during compilation must still be visible to the next make.
                units[file] = {
                    dep: digest(dep) if Path(dep).stat().st_mtime_ns <= started else None
                    for dep in deps
                }
            data = {"config": config, "units": units, "digest": checksum(library)}
            saved = Path(tmp) / "compiler.json"
            saved.write_text(json.dumps(data))
            os.replace(library, archive)
            os.replace(saved, manifest)
        subprocess.run([*cc, "-o", output, archive, "-lm"], check=True)
        os.utime(output, ns=(started, started))


if __name__ == "__main__":
    split = sys.argv.index("--")
    build(Path(sys.argv[1]), sys.argv[2], sys.argv[3:split], sys.argv[split + 1:])
