# Covers: stdlib._warnings
from _warnings import warn_explicit, warn, filters, _filters_mutated
import warnings
import _warnings

print(warn is warnings.warn, warn_explicit is warnings.warn_explicit)
print(filters is warnings.filters, _warnings._onceregistry is warnings.onceregistry)
with warnings.catch_warnings(record=True) as log:
    print(_warnings.filters is filters, filters is warnings.filters)
    warnings.simplefilter('default')
    registry = {}
    for number in (2, 2, 3):
        warn_explicit('test', RuntimeWarning, 'origin.py', number, registry=registry)
    _filters_mutated()
    warn_explicit('test', RuntimeWarning, 'origin.py', 3, registry=registry)
    print([(w.filename, w.lineno, str(w.message)) for w in log])
print(warnings.filters is filters)
