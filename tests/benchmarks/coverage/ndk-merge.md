# Android NDK coverage merge

On Linux, combining 123 saved captures with the 18,453-entry base took a median of
2.505 seconds of process CPU time at `9e6ab2abe` and 0.141 seconds with one
inventory index per merge. The three samples in seconds were 2.572, 2.484,
2.505 and 0.146, 0.129, 0.141. These are consecutive runs per revision on the
same machine. The measurements exclude file loading, receipt verification,
HTML rendering and deployment.

All six results had 6,095 verified entries, 12,358 untested entries and SHA-256
`8fa87f3e199b3d337a6fb87371a346760ceb45005f860e6b94787780cbabcfbd`.
The digest covers the ordered output including measured values, targets and device
metadata. New captures will change it.

Run from the SDK root with Python 3.13.

```sh
PYTHONPATH=scripts python3 -B - <<'PY'
import hashlib, json, time
import site_ndk as ndk

base = json.loads(ndk.REPORT.read_bytes())
captures = {name: json.loads(path.read_bytes()) for name, (path, _, _) in ndk.CAPTURES.items()}
for _ in range(3):
    start = time.process_time()
    report = ndk.combine(base, captures)
    elapsed = time.process_time() - start
    data = json.dumps(report, separators=(',', ':')).encode()
    print(elapsed, report['verified'], report['untested'], hashlib.sha256(data).hexdigest())
PY
```
