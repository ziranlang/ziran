# Covers: stdlib.linecache
# Calls: stdlib.linecache.checkcache stdlib.linecache.clearcache stdlib.linecache.getline stdlib.linecache.lazycache
from linecache import lazycache, checkcache, getlines, getline, cache, clearcache

class Loader:
    def get_source(self, name):
        print('load', name)
        return 'alpha\r\nbeta\n\ngamma'

context = {'__loader__': Loader(), '__name__': 'sample'}
print(lazycache('<cell>', context), lazycache('pkg/module.py', {}))
print(lazycache('pkg/module.py', context), lazycache('pkg/module.py', context))
print(len(cache['pkg/module.py']))
checkcache()
print(getlines('pkg/module.py'))
print(lazycache('pkg/module.py', context), cache['pkg/module.py'][1])
print(repr(getline(filename='pkg/module.py', lineno=4)))
clearcache()
print(getlines('pkg/module.py', module_globals=context))
