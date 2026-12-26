# Covers: stdlib.gettext stdlib.io stdlib.struct
# Calls: stdlib.gettext.GNUTranslations stdlib.gettext.GNUTranslations.charset stdlib.gettext.GNUTranslations.gettext stdlib.gettext.GNUTranslations.info stdlib.gettext.GNUTranslations.ngettext stdlib.gettext.GNUTranslations.npgettext stdlib.gettext.GNUTranslations.pgettext
from gettext import GNUTranslations
from io import BytesIO
from struct import pack

def catalog(entries,order):
    keys=sorted(entries)
    size=len(keys)
    start=28+16*size
    offsets=b''
    body=b''
    for group in [keys,[entries[key] for key in keys]]:
        for value in group:
            data=value.encode()
            offsets+=pack(order+'II',len(data),start+len(body))
            body+=data+b'\x00'
    return pack(order+'7I',0x950412de,0,size,28,28+size*8,0,0)+offsets+body

messages={'':'Project-Id-Version: zx\nContent-Type: text/plain; charset=UTF-8\nPlural-Forms: nplurals=3; plural=(n==1 ? 0 : n==2 ? 1 : 2);\n','hello':'¡Buen día!','verb\x04open':'abrir','apple\x00apples':'una\x00dos\x00muchas','box\x04item\x00items':'cosa\x00par\x00cosas'}
for order in ['<','>']:
    t=GNUTranslations(BytesIO(catalog(messages,order)))
    print(t.info(), t.charset(),t.gettext('hello'),t.gettext('apple'),t.gettext('absent'))
    print(t.pgettext('verb','open'),t.pgettext('adj','open'))
    for n in [0,1,2,3]:
        print(t.ngettext('apple','apples',n),t.npgettext('box','item','items',n),t.npgettext('other','item','items',n))
