# Covers: stdlib.dbm stdlib.shelve stdlib.pickle
# Calls: stdlib.dbm.dumb.open stdlib.shelve.DbfilenameShelf.close stdlib.shelve.DbfilenameShelf.items stdlib.shelve.open
import dbm.dumb
import shelve
import pickle

with shelve.Shelf(dbm.dumb.open('data', 'n'), writeback=True) as s:
    s['café'] = {'a':[1,2]}
    s['n'] = 5
    s['café']['a'].append(4)
    print(len(s),list(s),s['café'] is s['café'],s.get('other',10))
    print(pickle.loads(s.dict[b'caf\xc3\xa9']))
    print(s.sync(),s.cache,pickle.loads(s.dict[b'caf\xc3\xa9']))
    s['café']['a'].append(7)
    del s['n']
with shelve.open('data',flag='r') as s:
    print(s['café'], 'n' in s, list(s.items()),s['café'] is s['café'])
print(s.close())
try:
    print(len(s))
except ValueError as e:
    print(str(e))
