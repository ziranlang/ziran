# Covers: stdlib.mimetypes stdlib.mimetypes.common_types stdlib.mimetypes.encodings_map stdlib.mimetypes.inited stdlib.mimetypes.suffix_map stdlib.mimetypes.types_map
# Calls: stdlib.mimetypes.MimeTypes stdlib.mimetypes.MimeTypes.add_type stdlib.mimetypes.MimeTypes.guess_all_extensions stdlib.mimetypes.MimeTypes.guess_extension stdlib.mimetypes.MimeTypes.guess_file_type stdlib.mimetypes.MimeTypes.read stdlib.mimetypes.MimeTypes.readfp stdlib.mimetypes.guess_type stdlib.mimetypes.init stdlib.mimetypes.read_mime_types
import mimetypes as m
import io

m.knownfiles = []
m.init()
print(m.__name__, len(m.__all__), m.inited)
print(len(m.types_map), len(m.common_types), len(m.suffix_map), len(m.encodings_map))
db = m.MimeTypes()
other = m.MimeTypes()
for path in ['plain.TXT', 'book.TGZ', 'x.unknown.gz', 'x.tar.Z', 'x.txt.GZ', '.txt', 'folder.txt/noext']:
    print(db.guess_file_type(path))
for url in ['https://ziran-lang.org/a.TGZ?query=1#part', 'data:,hello', 'data:text/café😀;charset=utf-8,body', 'data:no-comma', 'file.pic']:
    print(m.guess_type(url), m.guess_type(url, False))
db.add_type('text/café😀', '.café😀')
print(db.guess_file_type('x.CAFÉ😀.gz'))
print(db.guess_extension('TEXT/CAFÉ😀'))
db.add_type('text/custom', '.custom')
db.add_type('text/custom', '.another')
db.add_type('text/new', '.custom')
db.add_type('text/custom', '.common', False)
print(db.guess_all_extensions('TEXT/CUSTOM', False))
copy = db.guess_all_extensions('text/custom')
copy.append('.unregistered')
print(db.guess_all_extensions('text/custom'))
print(db.guess_file_type('a.common', strict=False))
print(other.guess_file_type('x.custom'))
db.suffix_map['.bundle'] = '.TGZ'
print(db.guess_file_type('x.BUNDLE'))
for depth in [33, 64, 128]:
    for i in range(depth):
        db.suffix_map['.chain' + str(i)] = '.chain' + str(i+1) if i+1 < depth else '.tar.gz'
    print(db.guess_file_type('x.chain0'))
db.suffix_map['.drop'] = ''
db.suffix_map['.slash'] = '/leaf.TXT'
print(db.guess_file_type('x.txt.drop.drop'), db.guess_file_type('x.slash'))
db.readfp(io.StringIO('text/one\u2003one\tuno # comment\r\ntext/é😀\u00a0é😀\n'))
print(db.guess_file_type('x.one'), db.guess_file_type('x.uno'), db.guess_file_type('x.É😀'))
class Path:
    def __fspath__(self):
        return 'a.café😀'
print(db.guess_file_type(Path()))
with open('real-mime.types', 'w', encoding='utf-8') as file:
    file.write('application/x-real real more\ntext/é😀 é😀\n')
db.read('real-mime.types')
print(db.guess_file_type('x.real'), db.guess_all_extensions('application/x-real'))
loaded = m.read_mime_types('real-mime.types')
print(loaded['.real'], loaded['.é😀'])
print(m.read_mime_types('does-not-exist.types'))
for callback in [lambda: db.guess_file_type('a.pic', False), lambda: db.guess_file_type(42), lambda: db.read('does-not-exist.types')]:
    try:
        callback()
    except Exception as error:
        print(type(error).__name__)
