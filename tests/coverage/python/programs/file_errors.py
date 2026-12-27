# Covers: stdlib.dbm.dumb.error.add_note stdlib.dbm.dumb.error.args stdlib.dbm.dumb.error.with_traceback stdlib.plistlib.InvalidFileException.add_note stdlib.plistlib.InvalidFileException.args stdlib.plistlib.InvalidFileException.with_traceback stdlib.shutil.Error stdlib.shutil.Error.add_note stdlib.shutil.Error.args stdlib.shutil.Error.with_traceback stdlib.shutil.SameFileError.add_note stdlib.shutil.SameFileError.args stdlib.shutil.SameFileError.with_traceback stdlib.wave.Error.add_note stdlib.wave.Error.args stdlib.wave.Error.with_traceback
import dbm.dumb as dumb
import plistlib
import shutil
import wave


def check(error, arguments, add_note, with_traceback):
    print(type(error).__name__, arguments.__get__(error))
    print(add_note(error, 'source'), add_note(error, 'context'), error.__notes__)
    try:
        raise error
    except BaseException as caught:
        print(caught is error, with_traceback(caught, None) is error, caught.__traceback__)


check(shutil.Error('failure'), shutil.Error.args,
      shutil.Error.add_note, shutil.Error.with_traceback)
check(shutil.SameFileError('failure'), shutil.SameFileError.args,
      shutil.SameFileError.add_note, shutil.SameFileError.with_traceback)
check(dumb.error('failure'), dumb.error.args,
      dumb.error.add_note, dumb.error.with_traceback)
check(plistlib.InvalidFileException('failure'), plistlib.InvalidFileException.args,
      plistlib.InvalidFileException.add_note, plistlib.InvalidFileException.with_traceback)
check(wave.Error('failure'), wave.Error.args,
      wave.Error.add_note, wave.Error.with_traceback)
