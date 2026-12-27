# Covers: stdlib.gettext.GNUTranslations.BE_MAGIC stdlib.gettext.GNUTranslations.CONTEXT stdlib.gettext.GNUTranslations.VERSIONS
from gettext import GNUTranslations
from io import BytesIO
from struct import pack


def catalog(major):
    key = (GNUTranslations.CONTEXT % ('menu', 'save')).encode()
    value = b'guardar'
    magic = pack('<I', GNUTranslations.BE_MAGIC)
    header = pack('>6I', major << 16, 1, 28, 36, 0, 0)
    offsets = pack('>4I', len(key), 44, len(value), 45 + len(key))
    return BytesIO(magic + header + offsets + key + b'\x00' + value + b'\x00')


for version in GNUTranslations.VERSIONS:
    messages = GNUTranslations(catalog(version))
    print(version, messages.pgettext('menu', 'save'), messages.pgettext('file', 'save'))
try:
    GNUTranslations(catalog(max(GNUTranslations.VERSIONS) + 1))
except OSError as error:
    print(error.errno, error.strerror)
