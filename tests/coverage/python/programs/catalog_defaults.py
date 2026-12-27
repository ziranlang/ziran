# Covers: stdlib.gettext
# Calls: stdlib.gettext.textdomain stdlib.gettext.bindtextdomain stdlib.gettext.gettext stdlib.gettext.ngettext stdlib.gettext.pgettext stdlib.gettext.npgettext stdlib.gettext.dgettext stdlib.gettext.dngettext stdlib.gettext.dpgettext stdlib.gettext.dnpgettext stdlib.gettext.install stdlib.gettext.NullTranslations.install
import builtins
import gettext as gt

name = 'zx-absent-catalog'
print(gt.textdomain(), gt.textdomain(domain=name), gt.textdomain())
print(gt.bindtextdomain(name, 'locales'), gt.bindtextdomain(domain=name))
print(gt.bindtextdomain('other', localedir='extra'), gt.bindtextdomain(name))
print(gt.gettext('empty'), gt.dgettext('other', 'empty'))
print(gt.pgettext(context='title', message='open'), gt.dpgettext('other', 'menu', 'open'))
for count in (0, 1, 2):
    print(gt.ngettext('page', 'pages', n=count), gt.dngettext(name, 'box', 'boxes', count))
    print(gt.npgettext('menu', 'tab', 'tabs', count), gt.dnpgettext('other', 'menu', 'file', 'files', count))
try:
    gt.translation(name, 'locales', ['de'])
except FileNotFoundError as error:
    print(error.errno, error.strerror, error.filename, str(error))
null = gt.translation(name, 'locales', languages=[], fallback=True)
print(type(null).__name__, null.install(['gettext', 'ngettext']))
print(_('item'), gettext('note'), ngettext('row', 'rows', 2))
print(gt.install(name, 'locales', names=('npgettext', 'unknown')))
print(builtins._('title'), npgettext('menu', 'row', 'rows', 2), hasattr(builtins, 'unknown'))
