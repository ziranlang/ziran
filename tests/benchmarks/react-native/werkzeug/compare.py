"""Compare isolated Android builds of a shared Werkzeug screen."""

import argparse
import hashlib
import os
from pathlib import Path
import subprocess as sp
import time
from contextlib import ExitStack
from tempfile import TemporaryDirectory
import shutil
from validate import compare_screens

ROOT = Path(__file__).resolve().parents[4]
BUILD = ROOT / "apps/waozi/werkzeug/build"
SDK = Path(os.environ.get("ANDROID_HOME", Path.home() / "Android/Sdk"))
TOOLS = {"calculator": "Calculator", "taskmgr": "Task Manager", "clock": "Clock"}
ACTIVITY = {"react": "com.helloworld.MainActivity", "zx": "com.ziran.app.ZxActivity"}


def adb(serial, *args):
    return sp.check_output(["adb", "-s", serial, *args], timeout=60, text=True).strip()


def package_name(runtime, tool):
    suffix = "" if tool == "calculator" else f"{tool}."
    return f"org.ziranlang.werkzeug.{suffix}{runtime}"


def launch(serial, runtime, tool="calculator"):
    package = package_name(runtime, tool)
    apk = BUILD / f"{tool}-{runtime}.apk"
    if "Success" not in adb(serial, "install", "-r", str(apk)):
        raise RuntimeError(f"Install failed for {package}")
    digest = hashlib.sha256(apk.read_bytes()).hexdigest()
    installed = adb(serial, "shell", "pm", "path", package).removeprefix("package:")
    if adb(serial, "shell", "sha256sum", installed).split()[0] != digest:
        raise RuntimeError(f"Installed APK differs from {apk}")
    if tool == "taskmgr":
        for permission in ("DUMP", "PACKAGE_USAGE_STATS"):
            adb(
                serial,
                "shell",
                "pm",
                "grant",
                package,
                "android.permission." + permission,
            )
        adb(serial, "shell", "appops", "set", package, "GET_USAGE_STATS", "allow")
    open_app(serial, runtime, tool)
    return digest


def open_app(serial, runtime, tool):
    package = package_name(runtime, tool)
    adb(serial, "shell", "input", "keyevent", "KEYCODE_WAKEUP")
    result = adb(
        serial, "shell", "am", "start", "-W", "-n", f"{package}/{ACTIVITY[runtime]}"
    )
    if "Status: ok" not in result:
        raise RuntimeError(result)
    print(runtime, result, flush=True)


def require_focus(serial, runtime, tool="calculator"):
    windows = adb(serial, "shell", "dumpsys", "window", "windows")
    if not any(
        "mCurrentFocus=" in line and package_name(runtime, tool) + "/" in line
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


def capture(serial, runtime, path, tool="calculator"):
    require_focus(serial, runtime, tool)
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


def compare(args, viewer=None):
    if viewer is None:
        args.output.mkdir(parents=True, exist_ok=True)
    devices = sp.check_output(["adb", "devices"], text=True)
    with ExitStack() as stack:
        # Copy only the hardware profile. Never boot or modify the developer's data image.
        # Android checks the full profile capacity even for sparse userdata.
        home = Path(
            stack.enter_context(
                TemporaryDirectory(
                    prefix="werkzeug-avd-", dir=os.getenv("WERK_AVD_CACHE")
                )
            )
        )
        env = dict(os.environ, ANDROID_AVD_HOME=str(home), ANDROID_HOME=str(SDK))
        original = Path(os.getenv("ANDROID_AVD_HOME", Path.home() / ".android/avd"))
        config = original / (args.avd + ".avd") / "config.ini"
        emulators = {}
        first = int(os.getenv("WERK_EMULATOR_PORT", "5576"))
        for runtime, port in [("react", first), ("zx", first + 2)]:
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
        devices = {r: device[0] for r, device in emulators.items()}
        if viewer is not None:
            for runtime, serial in devices.items():
                launch(serial, runtime, args.tool)
            viewer(devices, args.tool)
            return
        for tool in TOOLS if args.tool == "all" else [args.tool]:
            run = target_args(args, tool)
            for runtime, serial in devices.items():
                launch(serial, runtime, tool)
            record(run, devices)
            montage(run)


def target_args(args, tool):
    run = argparse.Namespace(**vars(args))
    run.tool = tool
    if args.tool == "all":
        run.output = args.output / tool
    run.output.mkdir(parents=True, exist_ok=True)
    return run


def screens(tool):
    if tool == "taskmgr":
        return [
            ("processes", None),
            ("performance", (360, 190)),
            ("apps", (594, 190)),
            ("live", (110, 190)),
        ]
    if tool == "clock":
        return [
            ("clock", None),
            ("alarm", (270, 1390)),
            ("timer", (630, 1390)),
            ("stopwatch", (450, 1390)),
            ("running", (360, 1245)),
            ("stopped", (260, 1245)),
            ("reset", (465, 1245)),
        ]
    return [("basic", None), ("scientific", (525, 120))]


def record(args, devices):
    for name, tap in screens(args.tool):
        if tap:
            for runtime, serial in devices.items():
                require_focus(serial, runtime, args.tool)
                adb(serial, "shell", "input", "tap", str(tap[0]), str(tap[1]))
        time.sleep(6 if name == "processes" else 2)
        for runtime, serial in devices.items():
            capture(serial, runtime, args.output / f"{runtime}-{name}.png", args.tool)


def montage(args):
    for name, _ in screens(args.tool):
        files = [args.output / f"{runtime}-{name}.png" for runtime in ACTIVITY]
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

    compare_screens(args.output, args.tool, screens(args.tool))


def phone(args):
    serial = os.environ.get("ANDROID_SERIAL")
    if not serial or adb(serial, "shell", "getprop", "ro.serialno") != serial:
        raise ValueError("Set ANDROID_SERIAL to the USB device serial")
    if (
        adb(serial, "shell", "wm", "size").split()[-1] != "720x1560"
        or adb(serial, "shell", "wm", "density").split()[-1] != "280"
    ):
        raise ValueError("Expected 720x1560 at 280 dpi")
    args.output.mkdir(parents=True, exist_ok=True)
    for runtime in ACTIVITY:
        launch(serial, runtime, args.tool)
        record(args, {runtime: serial})
    montage(args)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--avd", default="werk-test")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--tool", choices=[*TOOLS, "all"], default="calculator")
    parser.add_argument("--phone", action="store_true")
    args = parser.parse_args()
    if args.phone:
        for tool in TOOLS if args.tool == "all" else [args.tool]:
            phone(target_args(args, tool))
    else:
        compare(args)
