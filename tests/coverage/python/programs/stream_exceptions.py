# Covers: stdlib.io.BlockingIOError stdlib.io.BlockingIOError.add_note stdlib.io.BlockingIOError.args stdlib.io.BlockingIOError.characters_written stdlib.io.BlockingIOError.errno stdlib.io.BlockingIOError.filename stdlib.io.BlockingIOError.filename2 stdlib.io.BlockingIOError.strerror stdlib.io.BlockingIOError.with_traceback stdlib.io.UnsupportedOperation stdlib.io.UnsupportedOperation.add_note stdlib.io.UnsupportedOperation.args stdlib.io.UnsupportedOperation.characters_written stdlib.io.UnsupportedOperation.errno stdlib.io.UnsupportedOperation.filename stdlib.io.UnsupportedOperation.filename2 stdlib.io.UnsupportedOperation.strerror stdlib.io.UnsupportedOperation.with_traceback
import io

print(issubclass(io.UnsupportedOperation, OSError), issubclass(io.UnsupportedOperation, ValueError))
print(io.BlockingIOError is BlockingIOError)
err = io.BlockingIOError(11, 'try later', 3)
print(io.BlockingIOError.errno.__get__(err), io.BlockingIOError.strerror.__get__(err))
print(io.BlockingIOError.filename.__get__(err), io.BlockingIOError.filename2.__get__(err))
print(io.BlockingIOError.characters_written.__get__(err), io.BlockingIOError.args.__get__(err))
print(io.BlockingIOError.add_note(err, 'retry'), err.__notes__, io.BlockingIOError.with_traceback(err, None) is err)
bad = io.UnsupportedOperation('write')
print(io.UnsupportedOperation.errno.__get__(bad), io.UnsupportedOperation.strerror.__get__(bad))
print(io.UnsupportedOperation.filename.__get__(bad), io.UnsupportedOperation.filename2.__get__(bad))
print(io.UnsupportedOperation.args.__get__(bad))
print(io.UnsupportedOperation.add_note(bad, 'read only'), bad.__notes__)
print(io.UnsupportedOperation.with_traceback(bad, None) is bad)
try:
    io.UnsupportedOperation.characters_written.__get__(bad)
except AttributeError as error:
    print(str(error))
