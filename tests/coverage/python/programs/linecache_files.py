# Covers: stdlib.linecache
import linecache as lc
from pathlib import Path

p = Path('sample.py')
p.write_bytes(b'first\r\nsecond\rthird')
print(lc.__all__, lc.getlines('sample.py'))
print([lc.getline('sample.py', index) for index in [0, 1, 2, 3, 4, -1]])
print(lc.cache['sample.py'][0], lc.cache['sample.py'][3])
p.write_text('changed\n')
print(lc.getlines('sample.py'))
print(lc.checkcache(filename='sample.py'), lc.getlines('sample.py'))
p.write_text('more text')
print(lc.updatecache('sample.py'))
p.unlink()
print(lc.checkcache(), 'sample.py' in lc.cache, lc.getlines('sample.py'))
print(lc.clearcache(), len(lc.cache), lc.getlines('<stdin>'))
