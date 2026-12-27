# Covers: stdlib.encodings.search_function
import codecs
import encodings

for name in ('utf8', 'UTF-8', 'utf-8', 'utf_8', 'LATIN1', 'ascii', 'latin-1', '646', 'us-ascii', 'not.real', b'ascii'):
    entry = encodings.search_function(name)
    print(name, entry is encodings.search_function(name))
    if entry is not None:
        print(entry.name, entry.encode('éx', 'replace'), entry.decode(b'abc'))
        if isinstance(name, str):
            print(entry is codecs.lookup(name))
codecs.register(lambda key: codecs.lookup('utf8') if key == 'custom_name' else None)
print(encodings.search_function('custom_name'), codecs.lookup('custom_name').name)
