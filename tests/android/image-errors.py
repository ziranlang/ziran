#!/usr/bin/env python3
"""A missing Android image names its resource, so a device log identifies it."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]
source = (ROOT / 'android/java/com/ziran/app/ZxActivity.java').read_text()
method = re.search(r'public Bitmap gpuImage\(int id,.*?\n    }\n', source, re.S).group()
assert '"image resource " + id + " is not registered"' in method, 'gpuImage must report the id'
assert 'image resource is not registered' not in source, 'no anonymous image errors remain'
print('image errors name their resource')
