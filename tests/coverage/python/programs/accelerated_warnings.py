# Covers: stdlib._warnings
import _warnings
import warnings

print(_warnings.filters is warnings.filters, _warnings._defaultaction == warnings.defaultaction)
with warnings.catch_warnings(record=True) as records:
    warnings.simplefilter('default')
    registry = {}
    for _ in range(3):
        _warnings.warn_explicit('again', RuntimeWarning, 'example.py', 15, registry=registry)
    _warnings.warn_explicit('separate', UserWarning, 'other.py', 5)
    _warnings.warn('direct', FutureWarning)
    print([(str(w.message), w.category.__name__, w.lineno) for w in records])
    print(('again', RuntimeWarning, 15) in registry)
    warnings.simplefilter('error', UserWarning)
    try:
        _warnings.warn('error')
    except UserWarning as error:
        print(type(error).__name__, str(error))
