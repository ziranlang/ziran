# Covers: stdlib.shelve stdlib.dbm
# Calls: stdlib.shelve.BsdDbShelf stdlib.shelve.BsdDbShelf.clear stdlib.shelve.BsdDbShelf.close stdlib.shelve.BsdDbShelf.first stdlib.shelve.BsdDbShelf.get stdlib.shelve.BsdDbShelf.items stdlib.shelve.BsdDbShelf.keys stdlib.shelve.BsdDbShelf.last stdlib.shelve.BsdDbShelf.next stdlib.shelve.BsdDbShelf.pop stdlib.shelve.BsdDbShelf.popitem stdlib.shelve.BsdDbShelf.previous stdlib.shelve.BsdDbShelf.set_location stdlib.shelve.BsdDbShelf.setdefault stdlib.shelve.BsdDbShelf.sync stdlib.shelve.BsdDbShelf.update stdlib.shelve.BsdDbShelf.values
import dbm.dumb
import shelve


class OrderedStore:
    """A cursor over the byte keys persisted by dbm.dumb."""
    def __init__(self, path, flag):
        self.store = dbm.dumb.open(path, flag)
        self.position = -1

    def keys(self):
        return sorted(self.store.keys())

    def __len__(self):
        return len(self.store)

    def __getitem__(self, key):
        return self.store[key]

    def __setitem__(self, key, value):
        self.store[key] = value

    def __delitem__(self, key):
        del self.store[key]

    def __contains__(self, key):
        return key in self.store

    def _at(self, index):
        keys = self.keys()
        if index < 0 or index >= len(keys):
            raise StopIteration
        self.position = index
        key = keys[index]
        return key, self.store[key]

    def first(self):
        return self._at(0)

    def last(self):
        return self._at(len(self.store) - 1)

    def __next__(self):
        return self._at(self.position + 1)

    def previous(self):
        return self._at(self.position - 1)

    def set_location(self, key):
        for i, item in enumerate(self.keys()):
            if item >= key:
                return self._at(i)
        raise KeyError(key)

    def close(self):
        self.store.close()

    def sync(self):
        self.store.sync()


shelf = shelve.BsdDbShelf(OrderedStore('shelf', 'n'), protocol=4, writeback=True)
shelf.update({'ç': [3], 'b': [2], 'a': [1]})
print(shelf.get('a'), shelf.setdefault('b', 6), shelf.setdefault('c', [4]))
shelf['a'].append(5)
print(shelf.sync(), list(shelf.keys()), list(shelf.items()), list(shelf.values()))
print(shelf.first(), shelf.next(), shelf.last(), shelf.previous())
print(shelf.set_location(b'ba'), shelf.next())
print(shelf.pop('c'), shelf.popitem(), shelf.close())
shelf = shelve.BsdDbShelf(OrderedStore('shelf', 'w'))
print(shelf.first(), shelf.last())
print(shelf.clear(), len(shelf), shelf.close())
