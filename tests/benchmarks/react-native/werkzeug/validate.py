"""Validate actual app pixels in the paired 720 × 1560 Android captures."""

import json
import re
import subprocess
from PIL import Image, ImageChops, ImageStat


def load(path):
    with Image.open(path) as source:
        if source.size != (720, 1560):
            raise ValueError(f"Unexpected display size in {path}")
        return source.convert("RGB")


def difference(a, b):
    return round(sum(ImageStat.Stat(ImageChops.difference(a, b)).mean) / (3 * 255), 5)


def selected_tab(image, tool):
    # Compare filled area across the tab strip. Text and rounded corners
    # make single-pixel probes unreliable across Android densities.
    if tool == "clock":
        counts = []
        for x in range(0, 720, 180):
            crop = image.crop((x, 1398, x + 180, 1468))
            counts.append(
                sum(
                    n
                    for n, (r, g, b) in crop.getcolors(65536)
                    if r > 145 and r - g > 45 and g - b > 23
                )
            )
        if max(counts) < 12 or counts.count(max(counts)) != 1:
            raise ValueError(f"Unclear Clock tab {counts}")
        return counts.index(max(counts))
    task = tool == "taskmgr"
    color = (150, 203, 198) if task else (227, 242, 253)
    y = 155 if task else 90
    width = 240 if task else 360
    areas = []
    for x in range(0, 720, width):
        crop = image.crop((x + 20, y, x + width - 20, y + 53))
        areas.append(
            sum(
                n
                for n, c in crop.getcolors(65536)
                if all(abs(v - w) <= 3 for v, w in zip(c, color))
            )
        )
    if sum(n > 3000 for n in areas) != 1:
        raise ValueError(f"Could not identify exactly one selected tab, areas {areas}")
    return areas.index(max(areas))


def compare_screens(output, tool, scenes):
    expected = {
        "processes": 0,
        "performance": 1,
        "apps": 2,
        "live": 0,
        "basic": 0,
        "scientific": 1,
        "clock": 0,
        "alarm": 1,
        "timer": 3,
        "stopwatch": 2,
        "running": 2,
        "stopped": 2,
        "reset": 2,
    }
    report = {}
    errors = []
    for scene, _ in scenes:
        pair = []
        entry = {}
        for runtime in ("react", "zx"):
            image = load(output / f"{runtime}-{scene}.png")
            pair.append(image.crop((0, 75, 720, 1440)))
            try:
                tab = selected_tab(image, tool)
                entry[runtime] = tab
                if tab != expected[scene]:
                    raise ValueError(f"selected tab {tab}, expected {expected[scene]}")
                if tool == "clock" and scene in (
                    "stopwatch",
                    "running",
                    "stopped",
                    "reset",
                ):
                    verify_watch(output, runtime, scene, image)
            except ValueError as error:
                errors.append(f"{runtime} {scene} {error}")
        entry["mean_absolute_rgb_error"] = difference(*pair)
        report[scene] = entry
    (output / "comparison.json").write_text(
        json.dumps({"scenes": report, "errors": errors}, indent=2) + "\n"
    )
    if errors:
        raise RuntimeError("\n".join(errors))
    print(tool, "verified", ", ".join(report), flush=True)


def verify_watch(output, runtime, scene, image):
    verify_control(image, scene == "running")
    face = (50, 425, 670, 880)
    initial = load(output / f"{runtime}-stopwatch.png").crop(face)
    change = difference(initial, image.crop(face))
    if scene in ("running", "stopped") and change < 0.002:
        raise ValueError("elapsed time did not advance")
    if scene == "reset" and change > 0.001:
        raise ValueError("reset did not restore the original display")


def digit(image, area):
    mask = image.crop(area).convert("L").point(lambda n: 255 if n < 130 else 0)
    box = mask.getbbox()
    if not box:
        raise ValueError("Missing calculator digit")
    return mask.crop(box).resize((32, 48))


def verify_result(path, tool):
    image = load(path)
    if tool == "calculator":
        # Match the displayed result to the phone's own keypad glyphs.
        result = digit(image, (510, 190, 695, 300))
        scores = {}
        for row in range(3):
            for col in range(3):
                x, y = 105 + col * 168, 587 + row * 140
                key = digit(image, (x - 45, y - 42, x + 45, y + 42))
                scores[7 - row * 3 + col] = (
                    ImageStat.Stat(ImageChops.difference(result, key)).mean[0] / 255
                )
        if min(scores, key=scores.get) != 5 or scores[5] > 0.22:
            raise ValueError(
                f"Expected a result of 5 in {path}, digit differences {scores}"
            )
        return {"result": 5}
    if tool == "taskmgr":
        text = subprocess.check_output(
            ["tesseract", str(path), "stdout", "--psm", "6"], text=True, timeout=15
        )
        # Inspect the PID cells only. Device process names and usage vary.
        pids = [
            int(pid)
            for pid in re.findall(r"\b(\d{3,5})\b(?=[^\n]*\d+[.,]\d+\s*MB)", text)
        ]
        if len(pids) < 3 or any(a <= b for a, b in zip(pids, pids[1:])):
            raise ValueError(f"Could not verify descending PIDs in {path}: {pids}")
        return {"descending_pid_count": len(pids)}
    if selected_tab(image, tool) != 2:
        raise ValueError("Stopwatch tab is not selected")
    verify_control(image, False)
    return {"selected_tab": 2}


def verify_control(image, running):
    color = (184, 66, 70) if running else (207, 133, 77)
    area = image.crop((130, 1110, 565, 1320))
    count = sum(
        n
        for n, c in area.getcolors(262144)
        if all(abs(v - w) < 5 for v, w in zip(c, color))
    )
    if count < 2000:
        raise ValueError("Start/Stop control not in the expected state")
