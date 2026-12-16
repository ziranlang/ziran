# Covers: stdlib.shutil stdlib.pathlib
from pathlib import Path
import shutil

Path('workspace').mkdir()
Path('workspace/outside').mkdir()
Path('workspace/outside/keep').write_text('hello')
Path('workspace/tree').mkdir()
Path('workspace/tree/link').symlink_to('../outside')
Path('workspace/tree/f').symlink_to('../outside/keep')
Path('workspace/tree/bad').symlink_to('nothing')
shutil.copytree('workspace/tree','workspace/dest',symlinks=True)
print(Path('workspace/dest/link').is_symlink(), Path('workspace/dest/f').read_text(), str(Path('workspace/dest/bad').readlink()))
shutil.copytree('workspace/tree','ignored',ignore_dangling_symlinks=True)
print(sorted(x.name for x in Path('ignored').iterdir()))
shutil.copytree('workspace/tree','nested/copy',ignore=shutil.ignore_patterns('bad'))
print(Path('nested/copy/link').is_symlink(), Path('nested/copy/f').read_text())
try:
    shutil.rmtree('workspace/tree/link')
except OSError:
    print('symlink')
shutil.rmtree('workspace/dest')
shutil.rmtree('workspace/tree')
print(Path('workspace/outside/keep').read_text(),Path('nested/copy/link/keep').read_text())
