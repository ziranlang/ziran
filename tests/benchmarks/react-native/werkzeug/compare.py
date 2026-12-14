"""Run two isolated Android emulators and capture the two Calculator surfaces."""

import argparse
import os
from pathlib import Path
import subprocess as sp
import time
from contextlib import ExitStack
from tempfile import TemporaryDirectory
import shutil

ROOT = Path(__file__).resolve().parents[4]
BUILD = ROOT / "apps/waozi/werkzeug/build"
SDK = Path(os.environ.get("ANDROID_HOME", Path.home() / "Android/Sdk"))
ACTIVITY = {"react": "com.helloworld.MainActivity", "zx": "com.ziran.app.ZxActivity"}


def adb(serial, *args):
    return sp.check_output(["adb", "-s", serial, *args], timeout=60, text=True).strip()


def launch(serial, runtime):
    package = f"org.ziranlang.werkzeug.{runtime}"
    apk = BUILD / f"calculator-{runtime}.apk"
    if "Success" not in adb(serial, "install", "-r", str(apk)):
        raise RuntimeError(f"Install failed for {package}")
    adb(serial, "shell", "input", "keyevent", "KEYCODE_WAKEUP")
    result = adb(
        serial, "shell", "am", "start", "-W", "-n", f"{package}/{ACTIVITY[runtime]}"
    )
    if "Status: ok" not in result:
        raise RuntimeError(result)
    print(runtime, result, flush=True)


def require_focus(serial, runtime):
    windows = adb(serial, "shell", "dumpsys", "window")
    if not any(
        "mCurrentFocus=" in line and f"org.ziranlang.werkzeug.{runtime}/" in line
        for line in windows.splitlines()
    ):
        print(
            [line for line in windows.splitlines() if "mCurrentFocus=" in line],
            flush=True,
        )
        print(
            adb(
                serial,
                "logcat",
                "-d",
                "-t",
                "120",
                "ReactNativeJS:E",
                "AndroidRuntime:E",
                "*:S",
            )[-1400:],
            flush=True,
        )
        raise RuntimeError(f"{runtime} is not focused on {serial}")


def capture(serial, runtime, path):
    require_focus(serial, runtime)
    with path.open("wb") as out:
        sp.run(
            ["adb", "-s", serial, "exec-out", "screencap", "-p"],
            stdout=out,
            check=True,
            timeout=10,
        )


def stop(process):
    if process.poll() is None:
        process.terminate()
        try:
            process.wait(10)
        except sp.TimeoutExpired:
            process.kill()
            process.wait()


def compare(args):
    args.output.mkdir(parents=True, exist_ok=True)
    devices = sp.check_output(["adb", "devices"], text=True)
    with ExitStack() as stack:
        # Copy only the hardware profile. Never boot or modify the developer's data image.
        home = Path(stack.enter_context(TemporaryDirectory(prefix="werk-avd-")))
        env = dict(os.environ, ANDROID_AVD_HOME=str(home), ANDROID_HOME=str(SDK))
        original = Path(os.getenv("ANDROID_AVD_HOME", Path.home() / ".android/avd"))
        config = original / (args.avd + ".avd") / "config.ini"
        emulators = {}
        for runtime, port in [("react", 5576), ("zx", 5578)]:
            serial = f"emulator-{port}"
            if serial in devices:
                raise RuntimeError(f"{serial} is busy")
            profile = home / f"{runtime}.avd"
            profile.mkdir()
            shutil.copyfile(config, profile / "config.ini")
            (home / f"{runtime}.ini").write_text(
                f"avd.ini.encoding=UTF-8\npath={profile}\n"
            )
            process = sp.Popen(
                [
                    str(SDK / "emulator/emulator"),
                    "-avd",
                    runtime,
                    "-port",
                    str(port),
                    "-no-window",
                    "-no-snapshot",
                    "-no-audio",
                    "-no-boot-anim",
                    "-gpu",
                    "swiftshader_indirect",
                    "-memory",
                    "1536",
                    "-cores",
                    "2",
                ],
                env=env,
            )
            stack.callback(stop, process)
            emulators[runtime] = (serial, process)
        for runtime, (serial, process) in emulators.items():
            for _ in range(60):
                if process.poll() is not None:
                    raise RuntimeError(f"{serial} exited before ADB connection")
                if serial + "\tdevice" in sp.check_output(
                    ["adb", "devices"], text=True
                ):
                    break
                time.sleep(1)
            else:
                raise RuntimeError(f"{serial} unavailable")
            deadline = time.monotonic() + 120
            while adb(serial, "shell", "getprop", "sys.boot_completed") != "1":
                if process.poll() is not None or time.monotonic() > deadline:
                    raise RuntimeError(f"{serial} did not boot")
                time.sleep(1)
            adb(serial, "shell", "wm", "size", "720x1560")
            adb(serial, "shell", "wm", "density", "320")
            adb(serial, "shell", "wm", "dismiss-keyguard")
            launch(serial, runtime)
        for name, taps in [("basic", []), ("scientific", [(525, 120)])]:
            for runtime, (serial, _) in emulators.items():
                for x, y in taps:
                    require_focus(serial, runtime)
                    adb(serial, "shell", "input", "tap", str(x), str(y))
            time.sleep(2)
            files = []
            for runtime, (serial, _) in emulators.items():
                path = args.output / f"{runtime}-{name}.png"
                capture(serial, runtime, path)
                files.append(path)
            sp.run(
                [
                    "montage",
                    *files,
                    "-tile",
                    "2x1",
                    "-geometry",
                    "360x780+2+0",
                    args.output / f"{name}.png",
                ],
                check=True,
            )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--avd", default="werk-test")
    parser.add_argument("--output", type=Path, required=True)
    compare(parser.parse_args())
