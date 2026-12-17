"""Pure log contract regressions; generated guest coverage is in groups.c."""
import importlib.util
from pathlib import Path

spec = importlib.util.spec_from_file_location('guest_check', Path(__file__).with_name('check.py'))
check = importlib.util.module_from_spec(spec)
spec.loader.exec_module(check)

def rejected(log, published, compiled):
    try:
        check.compiled_entries(log, dict(published=published, compiled=compiled))
    except AssertionError:
        return
    raise AssertionError('Accepted inconsistent counters')

def main():
    log = '''ZXGuest publish id=7 module=0 ns=1 bytes=2 bodies=2
ZXGuest publish id=9 module=0 ns=1 bytes=2 bodies=1
ZXGuest retire id=7 compiled=2
ZXGuest retire root=7 typed_id=7 compiled=0
ZXGuest retire root=7 typed_id=9 compiled=5
ZXGuest retire id=9 compiled=3
ZXGuest retire root=9 typed_id=9 compiled=0
'''
    assert check.compiled_entries(log, dict(published=2, compiled=10)) == 10
    # Old root-only equality would produce five, despite ten actual entries.
    assert sum(int(line.rsplit('=', 1)[1]) for line in log.splitlines()
               if line.startswith('ZXGuest retire id=')) == 5
    rejected(log, 2, 5)
    rejected(log, 2, 0)
    rejected(log.replace('ZXGuest retire root=7 typed_id=9 compiled=5\n', ''), 2, 10)
    rejected(log + 'ZXGuest retire root=7 typed_id=9 compiled=5\n', 2, 15)
    rejected(log + 'ZXGuest retire root=99 typed_id=9 compiled=1\n', 2, 11)
    rejected(log.replace('ZXGuest retire root=9 typed_id=9 compiled=0\n', ''), 2, 10)
    rejected(log.replace('ZXGuest retire root=7 typed_id=9 compiled=5\n', ''), 2, 5)
    rejected(log + 'ZXGuest retire root=7 typed_id=11 compiled=0\n', 2, 10)
    rejected(log + 'ZXGuest retire root=7 typed_id=9 compiled=-1\n', 2, 10)
    rejected(log.replace('ZXGuest retire id=9 compiled=3\n', ''), 2, 10)
    assert check.compiled_entries('', dict(published=0, compiled=0)) == 0
    rejected('', 0, 1)
    print('Exact guest ordinary/typed accounting contract passed')

if __name__ == '__main__':
    main()
