# Covers: stdlib.shelve stdlib.dbm
# Calls: stdlib.shelve.DbfilenameShelf stdlib.shelve.DbfilenameShelf.clear stdlib.shelve.DbfilenameShelf.get stdlib.shelve.DbfilenameShelf.keys stdlib.shelve.DbfilenameShelf.pop stdlib.shelve.DbfilenameShelf.setdefault stdlib.shelve.DbfilenameShelf.sync stdlib.shelve.DbfilenameShelf.update stdlib.shelve.DbfilenameShelf.values stdlib.shelve.Shelf.close stdlib.shelve.Shelf.update stdlib.shelve.Shelf.values
import dbm.dumb
import pickle
import shelve

# The filename constructor must recognize an existing dbm.dumb store.
with dbm.dumb.open('books', 'n') as store:
    store[b'page'] = pickle.dumps(1, 4)
for shelf in (shelve.Shelf({}), shelve.DbfilenameShelf('books', 'w', writeback=True)):
    print(shelf.get('page', 0))
    print(shelf.update({'abc': 1, 'café': 2}, third=3))
    print(sorted(shelf.keys()), sorted(shelf.values()))
    print(shelf.get('a', 4), shelf.setdefault('café', 9), shelf.setdefault('more', 6))
    print(shelf.pop('abc'), shelf.pop('abc', None), shelf.sync())
    print(shelf.clear(), list(shelf.keys()))
    print(shelf.close())
with shelve.DbfilenameShelf('books', 'r') as reopened:
    print(len(reopened))
