# Covers: stdlib.codecs.IncrementalDecoder stdlib.codecs.IncrementalEncoder
# Calls: stdlib.codecs.IncrementalDecoder.decode stdlib.codecs.IncrementalDecoder.getstate stdlib.codecs.IncrementalDecoder.reset stdlib.codecs.IncrementalDecoder.setstate stdlib.codecs.IncrementalEncoder.encode stdlib.codecs.IncrementalEncoder.getstate stdlib.codecs.IncrementalEncoder.reset stdlib.codecs.IncrementalEncoder.setstate
import codecs

for codec in (codecs.IncrementalEncoder('strict'), codecs.IncrementalDecoder('replace')):
    state = codec.getstate()
    print(codec.errors, state, codec.reset(), codec.setstate(state), codec.getstate())
    try:
        if isinstance(codec, codecs.IncrementalEncoder):
            codec.encode('text')
        else:
            codec.decode(b'input')
    except NotImplementedError as exc:
        print(type(exc).__name__, str(exc))
