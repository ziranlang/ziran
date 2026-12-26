# Covers: builtin.BlockingIOError.errno builtin.BlockingIOError.strerror builtin.BlockingIOError.filename builtin.BlockingIOError.filename2 builtin.BlockingIOError.characters_written builtin.BrokenPipeError.errno builtin.BrokenPipeError.strerror builtin.BrokenPipeError.filename builtin.BrokenPipeError.filename2 builtin.BrokenPipeError.characters_written builtin.ChildProcessError.errno builtin.ChildProcessError.strerror builtin.ChildProcessError.filename builtin.ChildProcessError.filename2 builtin.ChildProcessError.characters_written builtin.ConnectionAbortedError.errno builtin.ConnectionAbortedError.strerror builtin.ConnectionAbortedError.filename builtin.ConnectionAbortedError.filename2 builtin.ConnectionAbortedError.characters_written builtin.ConnectionError.errno builtin.ConnectionError.strerror builtin.ConnectionError.filename builtin.ConnectionError.filename2 builtin.ConnectionError.characters_written builtin.ConnectionRefusedError.errno builtin.ConnectionRefusedError.strerror builtin.ConnectionRefusedError.filename builtin.ConnectionRefusedError.filename2 builtin.ConnectionRefusedError.characters_written builtin.ConnectionResetError.errno builtin.ConnectionResetError.strerror builtin.ConnectionResetError.filename builtin.ConnectionResetError.filename2 builtin.ConnectionResetError.characters_written builtin.EnvironmentError.errno builtin.EnvironmentError.strerror builtin.EnvironmentError.filename builtin.EnvironmentError.filename2 builtin.EnvironmentError.characters_written builtin.FileExistsError.errno builtin.FileExistsError.strerror builtin.FileExistsError.filename builtin.FileExistsError.filename2 builtin.FileExistsError.characters_written builtin.FileNotFoundError.errno builtin.FileNotFoundError.strerror builtin.FileNotFoundError.filename builtin.FileNotFoundError.filename2 builtin.FileNotFoundError.characters_written builtin.IOError.errno builtin.IOError.strerror builtin.IOError.filename builtin.IOError.filename2 builtin.IOError.characters_written builtin.InterruptedError.errno builtin.InterruptedError.strerror builtin.InterruptedError.filename builtin.InterruptedError.filename2 builtin.InterruptedError.characters_written builtin.IsADirectoryError.errno builtin.IsADirectoryError.strerror builtin.IsADirectoryError.filename builtin.IsADirectoryError.filename2 builtin.IsADirectoryError.characters_written builtin.NotADirectoryError.errno builtin.NotADirectoryError.strerror builtin.NotADirectoryError.filename builtin.NotADirectoryError.filename2 builtin.NotADirectoryError.characters_written builtin.OSError.errno builtin.OSError.strerror builtin.OSError.filename builtin.OSError.filename2 builtin.OSError.characters_written builtin.PermissionError.errno builtin.PermissionError.strerror builtin.PermissionError.filename builtin.PermissionError.filename2 builtin.PermissionError.characters_written builtin.ProcessLookupError.errno builtin.ProcessLookupError.strerror builtin.ProcessLookupError.filename builtin.ProcessLookupError.filename2 builtin.ProcessLookupError.characters_written builtin.TimeoutError.errno builtin.TimeoutError.strerror builtin.TimeoutError.filename builtin.TimeoutError.filename2 builtin.TimeoutError.characters_written
"""Read and mutate OSError fields through the inherited native descriptors."""


def check(error, number, message, first, last, written):
    print(type(error).__name__, number.__get__(error), message.__get__(error),
          first.__get__(error), last.__get__(error))
    print(number.__set__(error, 7), message.__set__(error, 'changed'),
          first.__set__(error, 'source'), last.__set__(error, 'destination'))
    print(error.errno, error.strerror, error.filename, error.filename2, str(error))
    try:
        print(written.__get__(error))
    except AttributeError as problem:
        print(str(problem))
    print(written.__set__(error, 42), error.characters_written, written.__get__(error))
    print(written.__delete__(error), hasattr(error, 'characters_written'))


check(BlockingIOError(98, 'message', 'from', None, 'to'),
      BlockingIOError.errno, BlockingIOError.strerror,
      BlockingIOError.filename, BlockingIOError.filename2, BlockingIOError.characters_written)
check(BrokenPipeError(98, 'message', 'from', None, 'to'),
      BrokenPipeError.errno, BrokenPipeError.strerror,
      BrokenPipeError.filename, BrokenPipeError.filename2, BrokenPipeError.characters_written)
check(ChildProcessError(98, 'message', 'from', None, 'to'),
      ChildProcessError.errno, ChildProcessError.strerror,
      ChildProcessError.filename, ChildProcessError.filename2, ChildProcessError.characters_written)
check(ConnectionAbortedError(98, 'message', 'from', None, 'to'),
      ConnectionAbortedError.errno, ConnectionAbortedError.strerror,
      ConnectionAbortedError.filename, ConnectionAbortedError.filename2, ConnectionAbortedError.characters_written)
check(ConnectionError(98, 'message', 'from', None, 'to'),
      ConnectionError.errno, ConnectionError.strerror,
      ConnectionError.filename, ConnectionError.filename2, ConnectionError.characters_written)
check(ConnectionRefusedError(98, 'message', 'from', None, 'to'),
      ConnectionRefusedError.errno, ConnectionRefusedError.strerror,
      ConnectionRefusedError.filename, ConnectionRefusedError.filename2, ConnectionRefusedError.characters_written)
check(ConnectionResetError(98, 'message', 'from', None, 'to'),
      ConnectionResetError.errno, ConnectionResetError.strerror,
      ConnectionResetError.filename, ConnectionResetError.filename2, ConnectionResetError.characters_written)
check(EnvironmentError(98, 'message', 'from', None, 'to'),
      EnvironmentError.errno, EnvironmentError.strerror,
      EnvironmentError.filename, EnvironmentError.filename2, EnvironmentError.characters_written)
check(FileExistsError(98, 'message', 'from', None, 'to'),
      FileExistsError.errno, FileExistsError.strerror,
      FileExistsError.filename, FileExistsError.filename2, FileExistsError.characters_written)
check(FileNotFoundError(98, 'message', 'from', None, 'to'),
      FileNotFoundError.errno, FileNotFoundError.strerror,
      FileNotFoundError.filename, FileNotFoundError.filename2, FileNotFoundError.characters_written)
check(IOError(98, 'message', 'from', None, 'to'),
      IOError.errno, IOError.strerror,
      IOError.filename, IOError.filename2, IOError.characters_written)
check(InterruptedError(98, 'message', 'from', None, 'to'),
      InterruptedError.errno, InterruptedError.strerror,
      InterruptedError.filename, InterruptedError.filename2, InterruptedError.characters_written)
check(IsADirectoryError(98, 'message', 'from', None, 'to'),
      IsADirectoryError.errno, IsADirectoryError.strerror,
      IsADirectoryError.filename, IsADirectoryError.filename2, IsADirectoryError.characters_written)
check(NotADirectoryError(98, 'message', 'from', None, 'to'),
      NotADirectoryError.errno, NotADirectoryError.strerror,
      NotADirectoryError.filename, NotADirectoryError.filename2, NotADirectoryError.characters_written)
check(OSError(98, 'message', 'from', None, 'to'),
      OSError.errno, OSError.strerror,
      OSError.filename, OSError.filename2, OSError.characters_written)
check(PermissionError(98, 'message', 'from', None, 'to'),
      PermissionError.errno, PermissionError.strerror,
      PermissionError.filename, PermissionError.filename2, PermissionError.characters_written)
check(ProcessLookupError(98, 'message', 'from', None, 'to'),
      ProcessLookupError.errno, ProcessLookupError.strerror,
      ProcessLookupError.filename, ProcessLookupError.filename2, ProcessLookupError.characters_written)
check(TimeoutError(98, 'message', 'from', None, 'to'),
      TimeoutError.errno, TimeoutError.strerror,
      TimeoutError.filename, TimeoutError.filename2, TimeoutError.characters_written)

print(OSError.errno is FileNotFoundError.errno, OSError.errno.__get__(None, OSError) is OSError.errno)
for desc in (IOError.errno, PermissionError.characters_written):
    try:
        print(desc.__get__(ValueError()))
    except TypeError as problem:
        print(str(problem))
field = OSError.characters_written
error = OSError()
for value in (True, -2, -1, 2**64, 'a', None):
    try:
        print(field.__set__(error, value), field.__get__(error))
    except (AttributeError, ValueError, TypeError) as problem:
        print(type(problem).__name__, str(problem))
