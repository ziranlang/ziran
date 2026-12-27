# Covers: stdlib.filecmp stdlib.filecmp.dircmp.methodmap
# Calls: stdlib.filecmp.dircmp.phase0 stdlib.filecmp.dircmp.phase1 stdlib.filecmp.dircmp.phase2 stdlib.filecmp.dircmp.phase3 stdlib.filecmp.dircmp.phase4 stdlib.filecmp.dircmp.phase4_closure
from filecmp import dircmp
from pathlib import Path

for root in (Path('old'), Path('new')):
    (root / 'branch' / 'leaf').mkdir(parents=True)
    (root / 'branch' / 'leaf' / 'item').write_text(root.name)
    (root / 'stable').write_text('same')
    (root / 'changed').write_text(root.name)
    (root / root.name).touch()
compare = dircmp('old', 'new', shallow=False)
print(list(dircmp.methodmap))
print(compare.phase0(), compare.left_list, compare.right_list)
print(compare.phase1(), compare.common, compare.left_only, compare.right_only)
print(compare.phase2(), compare.common_dirs, compare.common_files, compare.common_funny)
print(compare.phase3(), compare.same_files, compare.diff_files, compare.funny_files)
print(compare.phase4(), list(compare.subdirs))
branch = compare.subdirs['branch']
print(compare.phase4_closure(), branch is compare.subdirs['branch'])
print(compare.subdirs['branch'].subdirs['leaf'].diff_files)
Path('new/late').touch()
print(compare.right_only)
print(dircmp.methodmap['right_list'](compare), compare.right_list)
print(compare.phase1(), compare.right_only)
