#!/usr/bin/env python3
"""ziran.toml's [app] renderer rides in the image, so ziran-run starts on it."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
MIME = "application/vnd.ziran.renderer"


def main():
    with tempfile.TemporaryDirectory(prefix="ziran-app-renderer-") as folder:
        app = Path(folder)
        env = {key: os.environ[key] for key in ("PATH", "LANG", "LD_LIBRARY_PATH") if key in os.environ}
        env.update(ZIRAN_ROOT=str(ROOT), HOME=str(app / "home"))
        for key in ("XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME"):
            env[key] = str(app / key.lower())
        source, image = app / "main.ts", app / "main.zx"
        source.write_text('import { print } from "ziran";\nprint("drawn");\n')

        def compile(app_table, success=True):
            (app / "ziran.toml").write_text('[package]\nname = "renderer"\n' + app_table)
            result = subprocess.run([str(ROOT / "build/ziran-compile"), "build", str(source),
                                     "--target", "zx", "-o", str(image)],
                                    env=env, capture_output=True, text=True, timeout=60)
            assert (result.returncode == 0) == success, result.stderr
            return result

        def renderers():
            details = subprocess.run([str(ROOT / "build/ziran-compile"), "inspect", str(image),
                                      "--details"], env=env, capture_output=True, text=True,
                                     check=True, timeout=15)
            data = image.read_bytes()
            return [data[item["offset"]:item["offset"] + item["size"]]
                    for item in json.loads(details.stdout)["resources"] if item["mime"] == MIME]

        for renderer in ("cpu", "gpu"):
            compile(f'\n[app]\nrenderer = "{renderer}"\n')
            assert renderers() == [renderer.encode()], renderers()
            subprocess.run([str(ROOT / "spec/zx-spec/build/zx01-check"), str(image)],
                           env=env, capture_output=True, check=True, timeout=15)
            executed = subprocess.run([str(ROOT / "build/ziran-run"), str(image)],
                                      env=env, capture_output=True, text=True, check=True,
                                      timeout=15)
            assert executed.stdout.strip() == "drawn", executed
        # Without the setting the image says nothing and the host keeps its own choice.
        compile("")
        assert renderers() == [], renderers()
        compile('\n[app]\nid = "xyz.example.renderer"\n')
        assert renderers() == [], renderers()
        wrong = compile('\n[app]\nrenderer = "vulkan"\n', False)
        assert 'renderer must be "gpu" or "cpu", got "vulkan"' in wrong.stderr, wrong.stderr
    print("App renderer image resource passed.")


if __name__ == "__main__":
    main()
