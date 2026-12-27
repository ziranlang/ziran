# Covers: stdlib.gettext
# Calls: stdlib.gettext.find stdlib.gettext.Catalog stdlib.gettext.translation stdlib.gettext.GNUTranslations.install
import builtins
import gettext
import struct
from pathlib import Path


def write_catalog(language, messages):
    directory = Path('i18n') / language / 'LC_MESSAGES'
    directory.mkdir(parents=True, exist_ok=True)
    path = directory / 'zx-desk.mo'
    keys = sorted(messages)
    count = len(keys)
    header = struct.pack('<7I', 0x950412de, 0, count, 28, 28 + 8 * count, 0, 0)
    offsets = b''
    data = b''
    for item in keys + [messages[k] for k in keys]:
        encoded = item.encode('ascii')
        offsets += struct.pack('<II', len(encoded), 28 + 16 * count + len(data))
        data += encoded + b'\0'
    path.write_bytes(header + offsets + data)
    return path


regional = write_catalog('de_AT', {'hello': 'servus', 'menu\x04new': 'neu'})
write_catalog('de', {'hello': 'hallo', 'red': 'rot', 'file\0files': 'Datei\0Dateien'})
write_catalog('fr', {'hello': 'salut', 'red': 'rouge', 'blue': 'bleu'})
for languages in (['de_AT.utf8', 'de', 'fr'], ['de', 'C', 'fr'], ['C'], [], ['fr', 'de']):
    print(gettext.find('zx-desk', 'i18n', languages))
    print(gettext.find('zx-desk', Path('i18n'), languages, all=True))
first = gettext.translation('zx-desk', 'i18n', languages=['de_AT', 'fr'])
print(first.gettext('hello'), first.gettext('red'), first.gettext('blue'))
print(first.pgettext('menu', 'new'), first.ngettext('file', 'files', 2))
regional.write_bytes(b'changed')
second = gettext.Catalog('zx-desk', localedir='./i18n', languages=['de_AT'])
print(gettext.Catalog is gettext.translation, first is second, first.info() is second.info())
print(second.gettext('hello'), second.gettext('blue'), first.gettext('blue'))
print(first.install(names=['ngettext', 'pgettext', 'ignored']))
print(_('hello'), builtins._('blue'), ngettext('file', 'files', 2), pgettext('menu', 'new'))
print(hasattr(builtins, 'ignored'))
