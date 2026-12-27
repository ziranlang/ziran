# Covers: stdlib.encodings.CodecRegistryError
# Calls: stdlib.encodings.CodecRegistryError.add_note stdlib.encodings.CodecRegistryError.with_traceback
import encodings

for error in (encodings.CodecRegistryError('invalid codec'), encodings.CodecRegistryError(4, 'no decoder')):
    try:
        raise error
    except encodings.CodecRegistryError as exc:
        print(type(exc).__name__, exc is error, isinstance(exc, LookupError), isinstance(exc, SystemError))
        print(str(exc), exc.add_note('registry'), exc.__notes__)
        print(exc.with_traceback(None) is exc, exc.__traceback__)
