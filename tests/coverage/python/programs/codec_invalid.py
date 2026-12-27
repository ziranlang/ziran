# Covers: stdlib.codecs.getincrementaldecoder stdlib.codecs.getincrementalencoder
import codecs

for name in ('utf8', 'latin1', 'ascii'):
    for factory in (codecs.getincrementaldecoder, codecs.getincrementalencoder):
        kind = factory(name)
        try:
            kind('strict', 'ignore')
        except TypeError as exc:
            print(str(exc))
        obj = kind()
        process = obj.decode if factory is codecs.getincrementaldecoder else obj.encode
        for method, args in ((obj.getstate, (1,)), (obj.setstate, ()), (obj.reset, (1,)),
                             (process, ()), (process, (1, 2, 3))):
            try:
                method(*args)
            except TypeError as exc:
                print(str(exc))
