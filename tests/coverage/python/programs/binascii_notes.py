# Covers: stdlib.binascii.Error stdlib.binascii.Incomplete
# Calls: stdlib.binascii.Error.add_note stdlib.binascii.Error.with_traceback stdlib.binascii.Incomplete.add_note stdlib.binascii.Incomplete.with_traceback
import binascii

for error in (binascii.Error('binary data'), binascii.Incomplete('short input')):
    try:
        raise error
    except (binascii.Error, binascii.Incomplete) as caught:
        print(type(caught).__name__, isinstance(caught, ValueError), caught is error)
        print(caught.add_note('read failed'), caught.__notes__)
        print(caught.with_traceback(None) is caught, caught.__traceback__)
