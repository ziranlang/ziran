# Covers: stdlib.copy.Error
# Calls: stdlib.copy.Error.add_note stdlib.copy.Error.with_traceback
import copy

error = copy.Error('could not copy')
print(error.args)
print(error.add_note('copying a record'), error.__notes__)
try:
    raise error
except copy.Error as caught:
    print(caught is error, caught.__traceback__ is not None)
    print(caught.with_traceback(None) is caught, caught.__traceback__)
