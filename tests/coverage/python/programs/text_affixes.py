# Covers: builtin.str.startswith builtin.str.endswith
text = '😀' + 'abcΔ' * 4096 + '🐍'
for part in ('😀', '🐍', '😀abc', 'Δ🐍', '', 'abc', '\ud83d', '\udc0d', ('z', '😀'), ('🐍', '')):
    print(str.startswith(text, part), str.endswith(text, part))
for part in (('😀', None), ('🐍', 1), ('other', None), ()):
    for method in (text.startswith, text.endswith):
        try:
            print(method(part))
        except TypeError as error:
            print(str(error))
