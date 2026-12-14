#!/usr/bin/env -S python3 -B
"""Open two live, isolated Android emulators and mirror gestures between them."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import subprocess
import tkinter as tk

from compare import adb, compare, open_app, require_focus


def frame(serial):
    return subprocess.check_output(
        ["adb", "-s", serial, "exec-out", "screencap", "-p"], timeout=10
    )


def show(devices, tool):
    root = tk.Tk()
    root.title("Werkzeug · " + ("Task Manager" if tool == "taskmgr" else "Calculator"))
    root.configure(bg="#20252b")
    root.resizable(False, False)
    scale = 2 if root.winfo_screenheight() >= 910 else 3
    mirror = tk.BooleanVar(value=True)
    presses = {}
    pending = {}
    labels = {}
    hint = "Tap or drag inside either screen"
    status = tk.StringVar(value=hint)

    def reopen(event=None):
        status.set(hint)
        for runtime, serial in devices.items():
            commands[runtime].append(
                workers[runtime].submit(open_app, serial, runtime, tool)
            )

    def send(runtime, command):
        serial = devices[runtime]
        require_focus(serial, runtime, tool)
        adb(serial, "shell", "input", *map(str, command))

    def release(event, runtime):
        if runtime not in presses:
            return
        x, y = presses.pop(runtime)
        end_x, end_y = event.x * scale, event.y * scale
        if not (0 <= end_x < 720 and 0 <= end_y < 1560):
            return
        cmd = ("tap", x, y)
        if max(abs(end_x - x), abs(end_y - y)) > 12:
            cmd = ("swipe", x, y, end_x, end_y, 280)
        for target in devices if mirror.get() else [runtime]:
            commands[target].append(workers[target].submit(send, target, cmd))

    def refresh():
        for runtime, serial in devices.items():
            try:
                queue = commands[runtime]
                while queue and queue[0].done():
                    queue.pop(0).result()
                shot = pending.get(runtime)
                if shot is not None:
                    if not shot.done():
                        continue
                    image = tk.PhotoImage(data=shot.result(), format="png").subsample(
                        scale
                    )
                    labels[runtime].configure(image=image)
                    labels[runtime].image = image
                pending[runtime] = workers[runtime].submit(frame, serial)
            except Exception as error:
                status.set(f"{runtime} · {error}")
                pending.pop(runtime, None)
        root.after(250, refresh)

    workers = {name: ThreadPoolExecutor(max_workers=1) for name in devices}
    commands = {name: [] for name in devices}
    try:
        for col, (runtime, title) in enumerate(
            [("react", "React Native · Hermes"), ("zx", "Ziran · ZX")]
        ):
            tk.Label(
                root, text=title, font=("sans", 12, "bold"), bg="#20252b", fg="white"
            ).grid(row=0, column=col, pady=8)
            label = tk.Label(
                root, bg="#14191d", bd=0, highlightthickness=0, padx=0, pady=0
            )
            label.grid(row=1, column=col, padx=5)
            label.bind(
                "<ButtonPress-1>",
                lambda e, r=runtime: presses.update({r: (e.x * scale, e.y * scale)}),
            )
            label.bind("<ButtonRelease-1>", lambda e, r=runtime: release(e, r))
            labels[runtime] = label
        controls = tk.Frame(root, bg="#20252b")
        controls.grid(row=2, column=0, pady=6)
        tk.Checkbutton(
            controls,
            text="Mirror gestures",
            variable=mirror,
            bg="#20252b",
            fg="white",
            selectcolor="#20252b",
        ).pack(side="left")
        tk.Button(controls, text="Reopen both", command=reopen).pack(side="left")
        root.bind("<F5>", reopen)
        tk.Label(
            root,
            textvariable=status,
            bg="#20252b",
            fg="#ccd7db",
            wraplength=720 // scale,
        ).grid(row=2, column=1)
        refresh()
        root.mainloop()
    finally:
        for worker in workers.values():
            worker.shutdown(cancel_futures=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--avd", default="werk-test")
    parser.add_argument("--tool", choices=["calculator", "taskmgr"], default="taskmgr")
    compare(parser.parse_args(), show)
