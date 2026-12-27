# Covers: stdlib.mimetypes.knownfiles
# Calls: stdlib.mimetypes.MimeTypes.guess_type stdlib.mimetypes.MimeTypes.read_windows_registry stdlib.mimetypes.add_type stdlib.mimetypes.guess_all_extensions stdlib.mimetypes.guess_extension stdlib.mimetypes.guess_file_type
import mimetypes as mime

mime.knownfiles = []
mime.init(files=mime.knownfiles)
mime.add_type('text/x-ziran', '.ziran')
mime.add_type('text/x-ziran', '.zir')
print(mime.guess_file_type('notes.ziran.gz'), mime.guess_file_type('notes.zir'))
print(mime.guess_all_extensions('text/x-ziran'), mime.guess_extension('text/x-ziran'))
db = mime.MimeTypes()
print(db.guess_type('https://example.org/file.txt.gz'), db.guess_type('data:text/csv,1,2'))
print(db.read_windows_registry(), db.guess_type('notes.ziran'))
