# Covers: JoinedStr FormattedValue builtin.print
word = '  Python 🐍  '.strip()
print(f'{word.upper()} {7:03d} {3.125:.3f} {word!r}')
print(' / '.join(['zx', 'ready']), len('a🐍b'), sep=':')
