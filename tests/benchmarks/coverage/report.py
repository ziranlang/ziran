"""Write a compact Markdown comparison from one run or disjoint groups of runs."""

import json
import sys
from collections import defaultdict
from pathlib import Path
from statistics import median


def summary(files):
    groups = defaultdict(list)
    seen = set()
    print("# Date and time coverage benchmarks\n")
    for path in files:
        report = json.loads(path.read_text())
        print(
            f"[{path.name}]({path.name}) · {report['measured']} · {report['runs']} rounds · {report['cpu']}\n"
        )
        for row in report["cases"]:
            key = (row["group"], row["name"], row["zone"])
            if key in seen:
                raise ValueError(f"Duplicate comparison {key}")
            seen.add(key)
            group = row["name"] if row["group"] == "conversions" else row["group"]
            groups[group].append(row)
    print(
        "Each row summarizes fresh processes. Times include startup, imports, execution and output. "
        "ZX compilation is separate. Ratios below 1 favor ZX. Each column is the median across "
        "matching cases, including the column of paired ZX/original ratios. Peak RSS is in MiB.\n"
    )
    print(
        "| Group | Matched | ZX ms | Original ms | ZX/original | ZX RSS | Original RSS | ZX compile ms |"
    )
    print("|---|---:|---:|---:|---:|---:|---:|---:|")
    matched = []
    for group, rows in sorted(groups.items()):
        good = [r for r in rows if "error" not in r]
        matched.extend(good)
        values = []
        if good:
            values = [median(r[engine]["median_ms"] for r in good) for engine in ("zx", "original")]
            values.append(median(r["zx_over_original"] for r in good))
            values.extend(
                median(r[engine]["peak_rss_kib"] for r in good) / 1024
                for engine in ("zx", "original")
            )
            values.append(median(r["compile_ms"] for r in good))
        print(
            f"| {group} | {len(good)}/{len(rows)} | "
            + " | ".join(f"{v:.2f}" for v in values)
            + " |"
        )
    print(
        f"\n{len(matched)} of {len(seen)} comparisons matched. "
        f"ZX had a lower median elapsed time in {sum(r['zx_over_original'] < 1 for r in matched)} of the matching cases.\n"
    )
    print("## Largest slowdowns against the originals\n")
    for row in sorted(matched, key=lambda r: -r["zx_over_original"])[:10]:
        if row["zx_over_original"] > 1:
            print(
                f"- `{row['name']}` ({row['zone']}) took {row['zx']['median_ms']:.2f} ms on ZX "
                f"and {row['original']['median_ms']:.2f} ms on the original ({row['zx_over_original']:.2f}×)."
            )
    for rows in groups.values():
        for row in rows:
            if "error" in row:
                print(f"- Excluded `{row['name']}` ({row['zone']}) because {row['error'][:160]}")


if __name__ == "__main__":
    summary([Path(arg) for arg in sys.argv[1:]])
