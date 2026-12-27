# Covers: stdlib.pickle.PickleError.add_note stdlib.pickle.PickleError.args stdlib.pickle.PickleError.with_traceback stdlib.pickle.PicklingError stdlib.pickle.PicklingError.add_note stdlib.pickle.PicklingError.args stdlib.pickle.PicklingError.with_traceback stdlib.pickle.UnpicklingError.add_note stdlib.pickle.UnpicklingError.args stdlib.pickle.UnpicklingError.with_traceback
import pickle as p

error = p.PickleError('wire')
print(type(error).__name__, p.PickleError.args.__get__(error))
print(p.PickleError.add_note(error, 'details'), error.__notes__)
print(p.PickleError.with_traceback(error, None) is error, error.__traceback__)
try:
    raise error
except p.PickleError as exc:
    print(exc is error, exc.__notes__, exc.with_traceback(None) is error)

error = p.PicklingError('input')
print(type(error).__name__, p.PicklingError.args.__get__(error))
print(p.PicklingError.add_note(error, 'details'), error.__notes__)
print(p.PicklingError.with_traceback(error, None) is error, error.__traceback__)
try:
    raise error
except p.PickleError as exc:
    print(exc is error, exc.__notes__, exc.with_traceback(None) is error)

error = p.UnpicklingError('output')
print(type(error).__name__, p.UnpicklingError.args.__get__(error))
print(p.UnpicklingError.add_note(error, 'details'), error.__notes__)
print(p.UnpicklingError.with_traceback(error, None) is error, error.__traceback__)
try:
    raise error
except p.PickleError as exc:
    print(exc is error, exc.__notes__, exc.with_traceback(None) is error)
