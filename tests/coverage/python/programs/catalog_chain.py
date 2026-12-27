# Covers: stdlib.gettext
# Calls: stdlib.gettext.NullTranslations.add_fallback stdlib.gettext.GNUTranslations.add_fallback
import gettext
import io
import struct


def translation(entries):
    keys = sorted(entries)
    count = len(keys)
    offsets = b''
    text = b''
    for key in keys + [entries[key] for key in keys]:
        data = key.encode('ascii')
        offsets += struct.pack('<II', len(data), 28 + count * 16 + len(text))
        text += data + b'\0'
    header = struct.pack('<7I', 0x950412de, 0, count, 28, 28 + count * 8, 0, 0)
    return gettext.GNUTranslations(io.BytesIO(header + offsets + text))


empty = gettext.NullTranslations()
primary = translation({'save': 'keep', 'edit\x04open': 'edit file', 'empty': ''})
secondary = translation({'save': 'sauver', 'file\x04open': 'ouvrir', 'empty': 'full',
                         'page\0pages': 'feuille\0feuilles'})
last = translation({'close': 'fermer', 'box\x04entry\0entries': 'article\0articles'})
print(empty.add_fallback(primary), primary.add_fallback(secondary), empty.add_fallback(last))
print(empty._fallback is primary, primary._fallback is secondary, secondary._fallback is last)
for catalog in (empty, primary, secondary, last):
    print([catalog.gettext(key) for key in ('save', 'empty', 'close', 'page', 'missing')])
    print([catalog.pgettext(ctx, 'open') for ctx in ('edit', 'file', 'other')])
    for n in (0, 1, 2):
        print(catalog.ngettext('page', 'pages', n), catalog.npgettext('box', 'entry', 'entries', n),
              catalog.npgettext('other', 'entry', 'entries', n))
