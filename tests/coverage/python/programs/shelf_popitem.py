# Covers: stdlib.shelve stdlib.dbm
# Calls: stdlib.shelve.Shelf.popitem stdlib.shelve.DbfilenameShelf.popitem
import dbm.dumb
import shelve

with dbm.dumb.open('books', 'n') as database:
    database[b'initialize'] = b''
    del database[b'initialize']
for shelf in (shelve.Shelf({}, writeback=True), shelve.DbfilenameShelf('books', 'w')):
    shelf['first'] = [1]
    shelf['second'] = [2]
    shelf['first'].append(3)
    print(shelf.popitem(), shelf.popitem(), len(shelf))
    try:
        shelf.popitem()
    except KeyError as error:
        print(error.args)
    shelf.close()
