# Covers: stdlib.shutil.ExecError stdlib.shutil.SpecialFileError
# Calls: stdlib.shutil.ExecError.add_note stdlib.shutil.ExecError.with_traceback stdlib.shutil.SpecialFileError.add_note stdlib.shutil.SpecialFileError.with_traceback
import shutil
from shutil import ExecError, SpecialFileError

for error in (shutil.ExecError('failed to run'), shutil.SpecialFileError('named pipe')):
    try:
        raise error
    except (ExecError, SpecialFileError) as caught:
        print(type(caught).__name__, isinstance(caught, OSError), caught is error)
        print(caught.add_note('source'), caught.__notes__)
        print(caught.with_traceback(None) is caught, caught.__traceback__)
