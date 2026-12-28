# Covers: stdlib.site
import os
import site
import sys

for parts in [('/a', 'b', '..', 'c'), ('//share', 'x'), ('/one', '/two'),
              ('/Café', '子', '.'), (b'/a', b'b/../c')]:
    print(site.makepath(*parts))

original = sys.path[:]
paths = sys.path
try:
    paths[:] = ['/a/b', '/a/./b', '/a/B', '/a/b/', '/b/../x', '/x']
    keys = site.removeduppaths()
    print(paths is sys.path, paths, sorted(keys))
    print(keys == site.removeduppaths(), paths)
    paths[:] = ['', '.', 'dir/..', 'missing', './missing']
    keys = site.removeduppaths()
    print(len(keys), paths == [os.getcwd(), os.path.join(os.getcwd(), 'missing')])
    with open('found', 'w') as stream:
        stream.write('present')
    paths[:] = ['found', './found', 'missing', None, '.']
    print(site._init_pathinfo() == {os.getcwd(), os.path.abspath('found')})
    try:
        site.removeduppaths()
    except TypeError as error:
        print(type(error).__name__, paths)
finally:
    paths[:] = original
print(sys.path is paths, sys.path == original)

previous = quit, exit, copyright, credits, license
site.setquit()
site.setcopyright()
current = quit, exit, copyright, credits, license
for before, after in zip(previous, current):
    print(type(after).__name__, after is before, repr(after) == repr(before))
