# Covers: stdlib.shutil
# Calls: stdlib.shutil.get_archive_formats stdlib.shutil.register_archive_format stdlib.shutil.unregister_archive_format
from shutil import get_archive_formats, register_archive_format, ReadError, RegistryError
import importlib
import shutil
import sys

print(shutil.__all__)
print(get_archive_formats is shutil.get_archive_formats, ReadError is shutil.ReadError,
      RegistryError is shutil.RegistryError, issubclass(ReadError, OSError))
print(shutil is sys.modules['shutil'], shutil is importlib.import_module('shutil'))
print(get_archive_formats.__module__, ReadError.__module__, RegistryError.__module__)
initial = get_archive_formats()
register_archive_format('test', print, description='custom')
from shutil import get_archive_formats as read_back
print(('test', 'custom') in read_back(), read_back is get_archive_formats)
shutil.unregister_archive_format('test')
print(initial == get_archive_formats())
