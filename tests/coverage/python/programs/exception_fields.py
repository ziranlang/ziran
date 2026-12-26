# Covers: builtin.SystemExit builtin.StopIteration builtin.NameError builtin.UnboundLocalError builtin.AttributeError builtin.ImportError builtin.ModuleNotFoundError
# Reads: builtin.AttributeError.name builtin.AttributeError.obj builtin.ImportError.msg builtin.ImportError.name builtin.ImportError.name_from builtin.ImportError.path builtin.ModuleNotFoundError.msg builtin.ModuleNotFoundError.name builtin.ModuleNotFoundError.name_from builtin.ModuleNotFoundError.path builtin.NameError.name builtin.StopIteration.value builtin.SystemExit.code builtin.UnboundLocalError.name
for error in (SystemExit(), SystemExit(3), SystemExit('stopped', 2)):
    print(error.args, error.code)
for error in (StopIteration(), StopIteration('last', 42)):
    print(error.args, error.value)
for cls in (NameError, UnboundLocalError):
    for error in (cls(), cls('missing', name='variable')):
        print(type(error).__name__, error.args, error.name)
obj = [1, 2]
for error in (AttributeError(), AttributeError('missing', obj=obj, name='field')):
    print(error.args, error.name, error.obj, error.obj is obj)
for cls in (ImportError, ModuleNotFoundError):
    for error in (cls(), cls('unavailable', name='module', path='module.py', name_from='member'), cls('a', 'b')):
        print(type(error).__name__, error.args, error.msg, error.name, error.path, error.name_from)
for cls in (NameError, UnboundLocalError, ImportError, ModuleNotFoundError, AttributeError):
    try:
        cls('oops', unexpected=3)
    except TypeError as error:
        print(str(error))
