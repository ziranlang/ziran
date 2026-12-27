# Covers: stdlib.binascii.Error stdlib.binascii.Incomplete
# Reads: stdlib.binascii.Error.args stdlib.binascii.Incomplete.args
import binascii

for error in (binascii.Error('invalid', 3), binascii.Incomplete(), binascii.Incomplete('prefix')):
    print(error.args)
    error.args = ('updated',)
    print(error.args, str(error))
for value in ('0', 'gg'):
    try:
        binascii.unhexlify(value)
    except binascii.Error as error:
        print(type(error) is binascii.Error, error.args)
