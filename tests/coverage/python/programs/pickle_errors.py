# Covers: stdlib.pickle stdlib._pickle stdlib.pickle.PickleError stdlib.pickle.UnpicklingError
import pickle, _pickle

for b in [b'', b'\x80', b'\x80\x06.', b'?', b'K', b'N', b'.', b'h\x00.', b'(1.', b'J\x01\x02.', b'\x80\x04\x95\x03\x00\x00\x00\x00\x00\x00\x00N.', b'\x80\x04\x8c\x04abc.']:
    try:
        print(_pickle.loads(b))
    except (pickle.PickleError, ValueError, EOFError) as e:
        print(type(e).__name__, str(e))
try:
    pickle.dumps(1, 6)
except ValueError as e:
    print(str(e))
print(pickle.loads(b'N.ignored'), pickle.UnpicklingError is _pickle.UnpicklingError)

try:
    raise pickle.UnpicklingError('truncated stream')
except pickle.PickleError as failure:
    print(failure.args)
