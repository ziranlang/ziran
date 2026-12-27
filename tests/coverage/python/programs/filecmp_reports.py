# Covers: stdlib.filecmp
# Calls: stdlib.filecmp.dircmp.report stdlib.filecmp.dircmp.report_partial_closure
import filecmp
from pathlib import Path

for name in ('old', 'new'):
    folder = Path(name)
    (folder / 'sub' / 'nested').mkdir(parents=True, exist_ok=True)
    (folder / 'shared').write_text('common')
    (folder / 'sub' / name).write_text(name)
    (folder / 'sub' / 'nested' / name).write_text(name)
comparison = filecmp.dircmp('old', 'new', shallow=False)
print(comparison.report())
print(comparison.report_partial_closure())
