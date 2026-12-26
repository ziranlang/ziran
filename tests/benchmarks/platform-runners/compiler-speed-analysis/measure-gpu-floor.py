"""Measure existing AMD hardware setup and transfer floors in fresh processes."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import statistics
import subprocess
import tempfile
import time

HERE = Path(__file__).resolve().parent
DESTINATION = HERE / 'gpu-transfer-floor.json'
assert not DESTINATION.exists()
source = HERE / 'gpu-transfer-floor.c'
icd = Path('/usr/share/vulkan/icd.d/radeon_icd.json')
assert icd.is_file(), 'AMD Vulkan driver absent; no alternate provider selected'
rows = []
with tempfile.TemporaryDirectory(prefix='gpu-floor-', dir=os.environ.get('TMPDIR')) as folder:
    executable = str(Path(folder) / 'gpu-transfer-floor')
    subprocess.run(['cc', '-std=c99', '-O2', '-Wall', '-Wextra', str(source),
                    '-lvulkan', '-o', executable], check=True, timeout=45)
    environment = dict(os.environ, VK_ICD_FILENAMES=str(icd))
    for name in ['DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS']:
        environment.pop(name, None)
    for repetition in range(7):
        for device in ([0, 1] if repetition % 2 == 0 else [1, 0]):
            start = time.perf_counter_ns()
            r = subprocess.run([executable, str(device)], env=environment, text=True,
                               capture_output=True, timeout=30)
            if r.returncode:
                failure = dict(valid=False, index=device, repetition=repetition,
                               code=r.returncode, stdout=r.stdout, stderr=r.stderr,
                               source_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),
                               icd=str(icd), rows=rows,
                               note='Hardware probe failed; no alternate provider or GPU timing claimed.')
                DESTINATION.with_suffix('.failed.json').write_text(json.dumps(failure, indent=2) + '\n')
                raise RuntimeError((device, r.returncode, r.stderr))
            row = json.loads(r.stdout)
            row.update(repetition=repetition, index=device,
                       process_wall_ms=(time.perf_counter_ns() - start) / 1e6,
                       stderr=r.stderr)
            assert row['vendor'] == 0x1002
            assert all(t['valid'] for t in row['transfers'])
            rows.append(row)
result = dict(valid=True, rows=rows, source_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),
              icd=str(icd), icd_sha256=hashlib.sha256(icd.read_bytes()).hexdigest(),
              cuda_tools={n: shutil.which(n) for n in ['nvcc', 'nvidia-smi']},
              note='No shader/pipeline or compiler computation. These are cost floors, not GPU compilation timings.')
DESTINATION.write_text(json.dumps(result, indent=2) + '\n')
for device in (0, 1):
    selected = [r for r in rows if r['index'] == device]
    print(selected[0]['device'], 'setup median/p95 ms',
          statistics.median(r['setup_ms'] for r in selected), max(r['setup_ms'] for r in selected))
    for i in range(3):
        print('bytes', selected[0]['transfers'][i]['bytes'], 'prepare / roundtrip median ms',
              statistics.median(r['transfers'][i]['prepare_ms'] for r in selected),
              statistics.median(r['transfers'][i]['roundtrip_ms'] for r in selected))
