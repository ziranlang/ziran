# Covers: stdlib.dbm.dumb.error
from dbm import dumb

for args in (('closed',), (0, 'index failed', 'data.dir', None, 'data.bak')):
    error = dumb.error(*args)
    print(error.args, error.errno, error.strerror, error.filename, error.filename2)
    try:
        print(error.characters_written)
    except AttributeError:
        print('no write count')
    error.characters_written = 19
    print(error.characters_written)
    del error.characters_written
    print(hasattr(error, 'characters_written'))
