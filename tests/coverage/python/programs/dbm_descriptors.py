# Covers: stdlib.dbm.dumb.error.errno stdlib.dbm.dumb.error.strerror stdlib.dbm.dumb.error.filename stdlib.dbm.dumb.error.filename2 stdlib.dbm.dumb.error.characters_written
from dbm import dumb

closed = dumb.error('DBM object has already been closed')
update = dumb.error(5, 'index update failed', 'records.dir', None, 'records.bak')
for error in (closed, update):
    print(error.args, dumb.error.errno.__get__(error), dumb.error.strerror.__get__(error))
    print(dumb.error.filename.__get__(error), dumb.error.filename2.__get__(error), str(error))

dumb.error.filename2.__set__(update, 'new.bak')
print(update.filename2, str(update))
dumb.error.filename2.__delete__(update)
print(update.filename2, str(update))

count = dumb.error.characters_written
try:
    count.__get__(update)
except AttributeError as exc:
    print(type(exc).__name__, str(exc))
for written in (0, 21, 309):
    count.__set__(update, written)
    print(count.__get__(update), update.characters_written)
count.__delete__(update)
print(hasattr(update, 'characters_written'))
