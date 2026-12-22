#!/usr/bin/env python3
"""Literal RN asset require shares static import resolution and embedding."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    with tempfile.TemporaryDirectory(prefix="ziran-static-assets-") as folder:
        app = Path(folder)
        env = {key: os.environ[key] for key in ("PATH", "LANG", "LD_LIBRARY_PATH") if key in os.environ}
        env.update(ZIRAN_ROOT=str(ROOT), HOME=str(app / "home"))
        for key in ("XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME"):
            env[key] = str(app / key.lower())
        (app / "src").mkdir()
        (app / "package.json").write_text("{}")
        (app / "globals.d.ts").write_text('declare module "*.png" { const id: number; export default id; }')
        # Existing synthetic test fixture, never a user's photo.
        png = (ROOT / "examples/counter/icon.png").read_bytes()
        (app / "src/icon.png").write_bytes(png)
        (app / "src/binary.bin").write_bytes(b"synthetic asset")
        source, image = app / "src/main.ts", app / "main.zx"

        def compile(text, success=True):
            source.write_text(text)
            result = subprocess.run([str(ROOT / "build/ziran-compile"), "build", str(source),
                                     "--target", "zx", "-o", str(image)],
                                    env=env, capture_output=True, text=True, timeout=60)
            assert (result.returncode == 0) == success, result.stderr
            return result

        compile('''import { print } from "ziran";
import imported from "./icon.png";
const first: number = require("./icon.png");
const again: number = require("./icon.png");
const other: number = require("./binary.bin");
print(typeof first, first === imported, first === again, first !== other);
''')
        details = subprocess.run([str(ROOT / "build/ziran-compile"), "inspect", str(image), "--details"],
                                 env=env, capture_output=True, text=True, check=True, timeout=15)
        resources = json.loads(details.stdout)["resources"]
        assert len(resources) == 2, resources
        assert {item["mime"] for item in resources} == {"image/png", "application/octet-stream"}, resources
        executed = subprocess.run([str(ROOT / "build/ziran-run"), str(image)],
                                  env=env, capture_output=True, text=True, check=True, timeout=15)
        assert executed.stdout.split() == ["number", "true", "true", "true"], executed

        missing = compile('const image = require("./missing-image.png");', False)
        assert "module or resource does not exist: ./missing-image.png" in missing.stderr, missing.stderr
        dynamic = compile('const path = "./icon.png"; const image = require(path);', False)
        assert "require() needs one literal asset path" in dynamic.stderr, dynamic.stderr
        unsupported = compile('const module = require("./module.ts");', False)
        assert "require() does not support this asset type: ./module.ts" in unsupported.stderr, unsupported.stderr
        compile('function require(value: number): number { return value + 1; }\n'
                'import { print } from "ziran"; print(require(42));')
        shadow = subprocess.run([str(ROOT / "build/ziran-run"), str(image)],
                                env=env, capture_output=True, text=True, check=True, timeout=15)
        assert shadow.stdout.strip() == "43", shadow
    print("Static asset require passed.")


if __name__ == "__main__":
    main()
