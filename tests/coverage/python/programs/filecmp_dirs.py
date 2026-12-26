# Covers: stdlib.filecmp
# Calls: stdlib.filecmp.dircmp stdlib.filecmp.dircmp.report_full_closure
from filecmp import dircmp
from pathlib import Path

for name in ['a', 'b']:
    root = Path(name)
    (root / 'd' / 'inner').mkdir(parents=True)
    (root / 'same').write_text('same')
    (root / 'diff').write_text(name)
    (root / 'd' / name).touch()
    (root / 'd' / 'inner' / name).touch()
    (root / name).touch()
Path('a/.git').mkdir()
Path('a/conflict').touch()
Path('b/conflict').mkdir()
d = dircmp('a', 'b', shallow=False)
print(d.left, d.right, d.hide, d.ignore)
print(d.left_list, d.right_list, d.common)
print(d.left_only, d.right_only, d.common_dirs, d.common_files, d.common_funny)
print(d.same_files, d.diff_files, d.funny_files)
print(list(d.subdirs), d.subdirs['d'].left_only, d.subdirs['d'].right_only)
d.report_full_closure()
print(dircmp('a', 'b', ignore=['a'], hide=['b']).left_only)
