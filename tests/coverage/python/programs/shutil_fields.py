# Covers: stdlib.shutil.Error stdlib.shutil.SameFileError stdlib.shutil.ExecError stdlib.shutil.SpecialFileError
# Reads: stdlib.shutil.Error.errno stdlib.shutil.Error.strerror stdlib.shutil.Error.filename stdlib.shutil.Error.filename2 stdlib.shutil.Error.characters_written stdlib.shutil.SameFileError.errno stdlib.shutil.SameFileError.strerror stdlib.shutil.SameFileError.filename stdlib.shutil.SameFileError.filename2 stdlib.shutil.SameFileError.characters_written stdlib.shutil.ExecError.args stdlib.shutil.ExecError.errno stdlib.shutil.ExecError.strerror stdlib.shutil.ExecError.filename stdlib.shutil.ExecError.filename2 stdlib.shutil.ExecError.characters_written stdlib.shutil.SpecialFileError.args stdlib.shutil.SpecialFileError.errno stdlib.shutil.SpecialFileError.strerror stdlib.shutil.SpecialFileError.filename stdlib.shutil.SpecialFileError.filename2 stdlib.shutil.SpecialFileError.characters_written
import shutil

for kind in (shutil.Error, shutil.SameFileError, shutil.ExecError, shutil.SpecialFileError):
    for error in (kind(), kind('failure'), kind(5, 'read error', 'input', None, 'output')):
        print(type(error) is kind, isinstance(error, OSError), isinstance(error, shutil.Error))
        print(error.args, error.errno, error.strerror, error.filename, error.filename2, str(error))
        error.characters_written = 9
        print(error.characters_written)
