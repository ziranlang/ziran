# Covers: stdlib.zipimport
import zipfile
import zipimport

with zipfile.ZipFile('lib.zip', 'w', compression=zipfile.ZIP_DEFLATED) as archive:
    archive.writestr('pkg/__init__.py', 'value = "é"\n')
    archive.writestr('pkg.py', 'value = 0\n')
    archive.writestr('pkg/nested.py', 'key = 42\r\n')
    archive.writestr('pkg/data', bytes(range(5)))
    archive.writestr('script.py', 'pass\n')
root = zipimport.zipimporter('lib.zip')
child = zipimport.zipimporter('lib.zip/pkg/')
for loader, name in ((root, 'pkg'), (root, 'script'), (child, 'pkg.nested')):
    print(loader.archive, repr(loader.prefix), loader.is_package(name), repr(loader.get_source(name)))
print(child.get_data('pkg/data'), root.get_data('lib.zip/pkg/data'))
try:
    child.get_data('lib.zip/missing')
except OSError as error:
    print(type(error).__name__, error.errno, error.filename)
try:
    root.get_source('absent')
except zipimport.ZipImportError as error:
    print(isinstance(error, ImportError), error.name, str(error))
with zipfile.ZipFile('lib.zip', 'a') as archive:
    archive.writestr('pkg/late.py', 'value = 7\n')
try:
    child.is_package('pkg.late')
except zipimport.ZipImportError:
    print('cached')
root.invalidate_caches()
print(child.get_source('pkg.late'))
with open('invalid.zip', 'w') as stream:
    stream.write('plain text')
for path in ('', 'invalid.zip', 'missing.zip', b'lib.zip'):
    try:
        zipimport.zipimporter(path)
    except (ImportError, TypeError) as error:
        print(type(error).__name__)
with zipfile.ZipFile('same', 'w') as archive:
    archive.writestr('same/__init__.py', 'value = 1')
    archive.writestr('same/module.py', 'n = 3')
    archive.writestr('module.py', 'n = 4')
loader = zipimport.zipimporter('same/same')
print(loader.get_source('same.module'), loader.get_data('same/module.py'))
print(zipimport.zipimporter('same').get_source('same'))
