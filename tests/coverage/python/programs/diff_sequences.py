# Covers: stdlib.difflib
# Calls: stdlib.difflib.diff_bytes
import difflib

for diff in (difflib.unified_diff, difflib.context_diff):
    output = difflib.diff_bytes(diff, [b'a\n', b'\xfe\n'], [b'a\n', b'\x80\n'], b'left', b'right', n=1)
    print(list(output))
try:
    print(list(difflib.diff_bytes(difflib.unified_diff, ['wrong'], [])))
except TypeError as error:
    print(str(error))
