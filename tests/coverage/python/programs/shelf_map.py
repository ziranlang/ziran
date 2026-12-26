# Covers: stdlib.shelve stdlib.pickle
# Calls: stdlib.pickle.loads stdlib.shelve.Shelf stdlib.shelve.Shelf.clear stdlib.shelve.Shelf.get stdlib.shelve.Shelf.items stdlib.shelve.Shelf.keys stdlib.shelve.Shelf.pop stdlib.shelve.Shelf.setdefault stdlib.shelve.Shelf.sync
from shelve import Shelf
from pickle import loads

for wb in [False,True]:
    data = {}
    with Shelf(data,protocol=4,writeback=wb) as s:
        s['text']=['a']
        s['text'].append('b')
        print(s['text'],s.get('missing'),s.setdefault('n',9))
        print('n' in s,len(s),list(s.keys()),list(s.items()))
        print(s.pop('n'),s.pop('n',7))
        s.sync()
        print([loads(v) for v in data.values()])
    with Shelf(data) as s:
        print(s['text'])
        s.clear()
        print(len(s))
