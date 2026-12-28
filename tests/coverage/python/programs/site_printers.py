# Covers: stdlib._sitebuiltins
# Stdin: "invalid\n\nq\n"
import _sitebuiltins

notice = _sitebuiltins._Printer('notice', 'one\ntwo')
print(repr(notice))
notice()
print(repr(_sitebuiltins._Printer('terms', 'body\n' * 24)))
with open('notice.txt', 'w', encoding='utf-8') as file:
    file.write('café\nend')
text = _sitebuiltins._Printer('about', 'other', ['notice.txt'], ['.'])
print(repr(text))
with open('notice.txt', 'w') as file:
    file.write('changed')
text()
pages = _sitebuiltins._Printer('pages', 'first\nsecond\nthird\nfourth\nlast')
pages.MAXLINES = 2
pages()
leave = _sitebuiltins.Quitter('leave', 'Ctrl-D')
print(repr(leave))
try:
    leave(7)
except SystemExit as error:
    print(error.code)
