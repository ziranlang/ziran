# Covers: stdlib.dbm.error stdlib.dbm.dumb.error
import dbm.dumb

for opener in (dbm.open, dbm.dumb.open):
    try:
        opener('absent', 'r')
    except dbm.error as error:
        print(type(error).__name__, isinstance(error, dbm.dumb.error))
print(issubclass(dbm.dumb.error, dbm.error), issubclass(ValueError, dbm.error))
