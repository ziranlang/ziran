# Covers: builtin.issubclass builtin.ArithmeticError builtin.AssertionError builtin.AttributeError builtin.BaseException builtin.BaseExceptionGroup builtin.BlockingIOError builtin.BrokenPipeError builtin.BufferError builtin.BytesWarning builtin.ChildProcessError builtin.ConnectionAbortedError builtin.ConnectionError builtin.ConnectionRefusedError builtin.ConnectionResetError builtin.DeprecationWarning builtin.EOFError builtin.EncodingWarning builtin.EnvironmentError builtin.Exception builtin.ExceptionGroup builtin.FileExistsError builtin.FileNotFoundError builtin.FloatingPointError builtin.FutureWarning builtin.GeneratorExit builtin.IOError builtin.ImportError builtin.ImportWarning builtin.IndentationError builtin.IndexError builtin.InterruptedError builtin.IsADirectoryError builtin.KeyError builtin.KeyboardInterrupt builtin.LookupError builtin.MemoryError builtin.ModuleNotFoundError builtin.NameError builtin.NotADirectoryError builtin.NotImplementedError builtin.OSError builtin.OverflowError builtin.PendingDeprecationWarning builtin.PermissionError builtin.ProcessLookupError builtin.PythonFinalizationError builtin.RecursionError builtin.ReferenceError builtin.ResourceWarning builtin.RuntimeError builtin.RuntimeWarning builtin.StopAsyncIteration builtin.StopIteration builtin.SyntaxError builtin.SyntaxWarning builtin.SystemError builtin.SystemExit builtin.TabError builtin.TimeoutError builtin.TypeError builtin.UnboundLocalError builtin.UnicodeDecodeError builtin.UnicodeEncodeError builtin.UnicodeError builtin.UnicodeTranslateError builtin.UnicodeWarning builtin.UserWarning builtin.ValueError builtin.Warning builtin.ZeroDivisionError
# Compare the immediate parent, transitively inherited handler and class name.
for child, parent in [
    (BaseExceptionGroup, BaseException),
    (Exception, BaseException),
    (GeneratorExit, BaseException),
    (KeyboardInterrupt, BaseException),
    (SystemExit, BaseException),
    (ArithmeticError, Exception),
    (AssertionError, Exception),
    (AttributeError, Exception),
    (BufferError, Exception),
    (EOFError, Exception),
    (ImportError, Exception),
    (LookupError, Exception),
    (MemoryError, Exception),
    (NameError, Exception),
    (OSError, Exception),
    (ReferenceError, Exception),
    (RuntimeError, Exception),
    (StopAsyncIteration, Exception),
    (StopIteration, Exception),
    (SyntaxError, Exception),
    (SystemError, Exception),
    (TypeError, Exception),
    (ValueError, Exception),
    (Warning, Exception),
    (BlockingIOError, OSError),
    (BytesWarning, Warning),
    (ChildProcessError, OSError),
    (ConnectionError, OSError),
    (DeprecationWarning, Warning),
    (EncodingWarning, Warning),
    (ExceptionGroup, BaseExceptionGroup),
    (FileExistsError, OSError),
    (FileNotFoundError, OSError),
    (FloatingPointError, ArithmeticError),
    (FutureWarning, Warning),
    (ImportWarning, Warning),
    (IndentationError, SyntaxError),
    (IndexError, LookupError),
    (InterruptedError, OSError),
    (IsADirectoryError, OSError),
    (KeyError, LookupError),
    (ModuleNotFoundError, ImportError),
    (NotADirectoryError, OSError),
    (NotImplementedError, RuntimeError),
    (OverflowError, ArithmeticError),
    (PendingDeprecationWarning, Warning),
    (PermissionError, OSError),
    (ProcessLookupError, OSError),
    (PythonFinalizationError, RuntimeError),
    (RecursionError, RuntimeError),
    (ResourceWarning, Warning),
    (RuntimeWarning, Warning),
    (SyntaxWarning, Warning),
    (TimeoutError, OSError),
    (UnboundLocalError, NameError),
    (UnicodeError, ValueError),
    (UnicodeWarning, Warning),
    (UserWarning, Warning),
    (ZeroDivisionError, ArithmeticError),
    (BrokenPipeError, ConnectionError),
    (ConnectionAbortedError, ConnectionError),
    (ConnectionRefusedError, ConnectionError),
    (ConnectionResetError, ConnectionError),
    (TabError, IndentationError),
    (UnicodeDecodeError, UnicodeError),
    (UnicodeEncodeError, UnicodeError),
    (UnicodeTranslateError, UnicodeError),
    (EnvironmentError, Exception),
    (IOError, Exception),
]:
    if child is BaseExceptionGroup:
        error = child('stop', [KeyboardInterrupt()])
    elif child is ExceptionGroup:
        error = child('errors', [ValueError()])
    elif child is UnicodeTranslateError:
        error = child('abc', 0, 1, 'invalid')
    elif child is UnicodeEncodeError:
        error = child('ascii', 'é', 0, 1, 'invalid')
    elif child is UnicodeDecodeError:
        error = child('ascii', b'abc', 0, 1, 'invalid')
    else:
        error = child('message')
    try:
        raise error
    except parent as caught:
        print(child.__name__, issubclass(child, parent), caught is error, isinstance(caught, Exception), isinstance(caught, BaseException))
print(IOError is OSError, EnvironmentError is OSError)
try:
    raise KeyboardInterrupt
except Exception:
    print('unexpected')
except BaseException:
    print('interrupted')
