# Covers: stdlib.gettext
# Calls: stdlib.gettext.NullTranslations stdlib.gettext.NullTranslations.charset stdlib.gettext.NullTranslations.gettext stdlib.gettext.NullTranslations.info stdlib.gettext.NullTranslations.ngettext stdlib.gettext.NullTranslations.pgettext stdlib.gettext.NullTranslations.npgettext
from gettext import c2py, NullTranslations

for expr in ['n != 1', 'n==1 ? 0 : n==2 ? 1 : 2', 'n%10==1 && n%100!=11 ? 0 : n%10>=2 && n%10<=4 && (n%100<10 || n%100>=20) ? 1 : 2', '!(n==0 || n>2)', 'n==0 ? 0 : 17 / n', '(n + 2) * 3 % 5']:
    plural=c2py(expr)
    print([plural(n) for n in [0,1,2,3,4,5,10,11,12,21,22,31,101,112]])
for expr in ['', 'n?1','(n','n[0]','n &&','n = 3','n'*1001]:
    try:
        c2py(expr)
    except ValueError as e:
        print(str(e))
empty=NullTranslations()
print(empty.info(),empty.charset(),empty.gettext('hi'),empty.pgettext('menu','open'))
print([empty.ngettext('a','b',n) for n in range(3)])
print([empty.npgettext('files', 'entry', 'entries', n) for n in (0, 1, 2)])
