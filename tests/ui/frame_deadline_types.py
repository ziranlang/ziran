"""Check frame declarations, including negative cases via @ts-expect-error."""
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[2]
subprocess.run([
    str(root / "node_modules/.bin/tsc"),
    "-p", "tests/ui/frame_deadline_types.tsconfig.json",
], cwd=root, check=True, timeout=120)
print("frame declarations: existing and scheduled returns accepted; invalid shapes rejected")
