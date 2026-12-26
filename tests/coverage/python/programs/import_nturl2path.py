# Covers: stdlib.nturl2path
# Calls: stdlib.nturl2path.pathname2url stdlib.nturl2path.url2pathname
import nturl2path as paths
from nturl2path import url2pathname, pathname2url

print(paths.__name__, paths.url2pathname is url2pathname)
for path in ['', 'a+b a', 'c:', 'C:/a b/100%', 'd:relative', r'\\server\share\file', r'\\?\unc\host\dir a', r'\\?\c:\folder', 'list/mañana/日/🛤']:
    url = pathname2url(path)
    print(repr(path), repr(url), repr(url2pathname(url)))
for url in ['//localhost/C:/temp', '///C|/a%2Fb', '/////host/path', 'a%3ab%7c', 'file+name%21', 'd|rel', 'a%zz']:
    print(url, repr(url2pathname(url)))
