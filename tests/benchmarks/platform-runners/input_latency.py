#!/usr/bin/env python3
"""Join bounded, PID-filtered Android input timing logs by event and scene ID."""

import argparse
import hashlib
import json
from pathlib import Path
import re

PREFIX = "ZX_INPUT\t"
FIELDS = {"input": 5, "dispatch": 3, "cpu": 2, "scene": 3,
          "submit": 2, "swap": 4, "drop": 2}
NS_PER_MS = 1_000_000


def collect(lines, max_records=100_000):
    records = {kind: {} for kind in FIELDS}
    count = 0
    for number, line in enumerate(lines, 1):
        if not line.startswith(PREFIX):
            continue
        count += 1
        if count > max_records:
            raise ValueError("Input timing record limit exceeded")
        parts = line.rstrip("\r\n").split("\t")
        if len(parts) < 3 or parts[1] != "1" or parts[2] not in FIELDS:
            raise ValueError(f"Unsupported input timing schema at line {number}")
        kind = parts[2]
        values = parts[3:]
        if len(values) != FIELDS[kind] or any(
                not re.fullmatch(r"-?[0-9]+", value) for value in values):
            raise ValueError(f"Invalid {kind} record at line {number}")
        values = tuple(map(int, values))
        if values[0] <= 0 or any(value < 0 or value >= 2**63
                                 for value in values[:-1]):
            raise ValueError(f"Invalid {kind} identity/stamp at line {number}")
        if kind == "swap":
            if values[-1] not in (-1, 1):
                raise ValueError(f"Invalid swap status at line {number}")
        elif values[-1] < 0 or values[-1] >= 2**63:
            raise ValueError(f"Invalid {kind} stamp at line {number}")
        key = values[0]
        if kind == "swap":
            records[kind].setdefault(key, []).append(values[1:])
        elif key in records[kind]:
            raise ValueError(f"Duplicate {kind} identity {key}")
        else:
            records[kind][key] = values[1:]

    if not records["input"]:
        raise ValueError("No input timing records; a normal APK emits none")
    for event in records["cpu"]:
        if event not in records["dispatch"]:
            raise ValueError(f"CPU timing {event} has no dispatch record")
    for event in records["dispatch"]:
        if event not in records["input"]:
            raise ValueError(f"Dispatch {event} has no input record")
    scenes_by_event = {}
    for scene, (event, published) in records["scene"].items():
        if event not in records["dispatch"]:
            raise ValueError(f"Scene {scene} has no matching input dispatch")
        scenes_by_event.setdefault(event, []).append((scene, published))
    for kind in ("submit", "swap", "drop"):
        for scene in records[kind]:
            if scene not in records["scene"]:
                raise ValueError(f"{kind} scene {scene} has no publication record")

    events = []
    for event, (event_ms, received_ms, before, after) in sorted(
            records["input"].items()):
        if event_ms > received_ms or not 0 < before <= after:
            raise ValueError(f"Input {event} has an invalid uptime bridge")
        # Both uptime readings have millisecond resolution. Bracketing the
        # receive sample also bounds thread preemption between clock calls.
        age = (received_ms - event_ms) * NS_PER_MS
        origin_low = before - age - NS_PER_MS
        origin_high = after - age + NS_PER_MS
        item = {"event_id": event, "event_uptime_ms": event_ms,
                "received_uptime_ms": received_ms,
                "receive_monotonic_bounds_ns": [before, after],
                "event_monotonic_bounds_ns": [origin_low, origin_high],
                "scenes": []}
        events.append(item)
        dispatch = records["dispatch"].get(event)
        if dispatch is None:
            item["outcome"] = "incomplete_dispatch"
            continue
        start, end = dispatch
        if not after <= start <= end:
            raise ValueError(f"Dispatch {event} has invalid clock ordering")
        item.update(dispatch_start_ns=start, dispatch_end_ns=end,
                    receive_to_dispatch_ms=(start - after) / NS_PER_MS,
                    dispatch_ms=(end - start) / NS_PER_MS)
        if event in records["cpu"]:
            item["dispatch_cpu_ms"] = records["cpu"][event][0] / NS_PER_MS
        for scene, published in sorted(scenes_by_event.get(event, [])):
            if not start <= published <= end:
                raise ValueError(f"Scene {scene} was published outside its dispatch")
            result = {"scene_id": scene, "published_ns": published}
            item["scenes"].append(result)
            submission = records["submit"].get(scene)
            swaps = records["swap"].get(scene, [])
            dropped = records["drop"].get(scene)
            if submission is None:
                if swaps or dropped:
                    raise ValueError(f"Scene {scene} has no submission record")
                result["outcome"] = "unsubmitted"
                continue
            submitted = submission[0]
            if submitted < end:
                raise ValueError(f"Scene {scene} submitted before dispatch returned")
            result.update(submitted_ns=submitted,
                          dispatch_to_submit_ms=(submitted - end) / NS_PER_MS)
            if dropped:
                if swaps or dropped[0] < submitted:
                    raise ValueError(f"Scene {scene} has an invalid drop")
                result.update(outcome="superseded", dropped_ns=dropped[0])
                continue
            successes = []
            attempts = []
            for swap_start, swap_end, status in sorted(swaps):
                if not submitted <= swap_start <= swap_end:
                    raise ValueError(f"Scene {scene} has invalid swap ordering")
                attempts.append({"start_ns": swap_start, "end_ns": swap_end,
                                 "status": status})
                if status == 1:
                    successes.append((swap_end, swap_start))
            result["swap_attempts"] = attempts
            if not successes:
                result["outcome"] = "swap_failed" if swaps else "not_presented"
                continue
            swap_end, swap_start = min(successes)
            result.update(
                outcome="presented", swap_start_ns=swap_start,
                swap_end_ns=swap_end,
                submit_to_swap_start_ms=(swap_start - submitted) / NS_PER_MS,
                swap_ms=(swap_end - swap_start) / NS_PER_MS,
                receive_to_swap_ms=(swap_end - after) / NS_PER_MS,
                input_to_swap_bounds_ms=[
                    max(0, swap_end - origin_high) / NS_PER_MS,
                    (swap_end - origin_low) / NS_PER_MS],
            )
        presented = [scene for scene in item["scenes"]
                     if scene["outcome"] == "presented"]
        if presented:
            first = min(presented, key=lambda scene: scene["swap_end_ns"])
            item.update(outcome="presented", first_presented_scene=first["scene_id"],
                        input_to_swap_bounds_ms=first["input_to_swap_bounds_ms"])
        elif not item["scenes"]:
            item["outcome"] = "dispatch_only"
        else:
            item["outcome"] = "not_presented"
    return {"schema": 1, "record_count": count,
            "metric": "input uptime to successful EGL swap return; excludes scanout",
            "clock_mapping": "bracketed uptime sample; both millisecond readings bounded",
            "events": events}


def digest(value):
    if not re.fullmatch(r"[0-9a-f]{64}", value):
        raise argparse.ArgumentTypeError("Use a lowercase SHA-256 digest")
    return value


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--log", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--package", required=True)
    parser.add_argument("--pid", type=int, required=True)
    parser.add_argument("--apk-sha256", type=digest, required=True)
    parser.add_argument("--image-sha256", type=digest, required=True)
    parser.add_argument("--require-presented", type=int, default=1)
    args = parser.parse_args()
    if args.pid <= 0 or args.require_presented < 1:
        parser.error("Use a positive PID and required sample count")
    if not re.fullmatch(r"[a-zA-Z][\w]*(?:\.[a-zA-Z][\w]*)+", args.package):
        parser.error("Use an Android application package identifier")
    if args.output.resolve() == args.log.resolve():
        parser.error("Output must preserve the source log")
    with args.log.open() as file:
        try:
            report = collect(file)
        except ValueError as error:
            parser.exit(1, str(error) + "\n")
    with args.log.open("rb") as file:
        log_sha256 = hashlib.file_digest(file, "sha256").hexdigest()
    report.update(package=args.package, pid=args.pid,
                  apk_sha256=args.apk_sha256, image_sha256=args.image_sha256,
                  raw_log=str(args.log), raw_log_sha256=log_sha256,
                  identity_source="provided by the device coordinator, not verified offline")
    args.output.write_text(json.dumps(report, indent=2) + "\n")
    successful = sum(event["outcome"] == "presented" for event in report["events"])
    if successful < args.require_presented:
        parser.exit(1, f"Only {successful} correlated presented inputs; report retained\n")
    print(f"{successful} correlated input-to-swap samples; scanout not measured")


if __name__ == "__main__":
    main()
