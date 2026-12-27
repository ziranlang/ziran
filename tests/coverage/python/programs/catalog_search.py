# Covers: stdlib.gettext
# Calls: stdlib.gettext.find stdlib.gettext.translation
import gettext
from pathlib import Path

for name in ('fr', 'fr_FR', 'fr.UTF-8', 'fr_FR.UTF-8', 'fr@city', 'fr_FR@city',
             'fr.UTF-8@city', 'fr_FR.UTF-8@city', 'de_DE', 'de'):
    folder = Path('messages') / name / 'LC_MESSAGES'
    folder.mkdir(parents=True)
    (folder / 'zx-local.mo').write_bytes(b'read')
langs = ['fr_FR.utf8@city', 'fr', 'de', 'POSIX', 'fr_FR']
print(gettext.find('zx-local', 'messages', languages=langs, all=True))
print(gettext.find('zx-local', 'messages', languages=iter(langs)))
opened = []


def load(file):
    opened.append(file.name)
    print(file.read())
    return gettext.NullTranslations()


for languages in (['de'], ['de', 'fr'], ['fr']):
    result = gettext.translation('zx-local', 'messages', languages, class_=load)
    count = 0
    while result is not None:
        count += 1
        result = result._fallback
    print(count, opened)
