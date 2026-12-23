"""Searches in texts with lone surrogates and U+FFFF compare the characters themselves."""
a, b, r = '\ud800', '\uffff', '\ufffd'
print(b in a, r in a, a in a, a in b, a in '😀', '\ude00' in '😀', '\ud83d' in 'x😀')
t = 'x\ud800y\uffffz\ufffd😀'
for s in (a, b, r, '\ud83d', '\ude00', '😀', 'y\uffff', '\ud800y'):
    print(ascii(s), t.find(s), t.rfind(s), t.count(s), ascii(t.replace(s, '-')), ascii(t.split(s)), ascii(t.rsplit(s, 1)), ascii(t.partition(s)), t.startswith(s), t.endswith(s), (s + 'q').startswith(s), t.index(s) if s in t else None)
print(ascii(t.strip('x😀')), ascii(t.strip('\ud83d')), a < b, a == b, r == a, {a: 1, b: 2, r: 3}.get(r), len({a, b, r}))
u = 'a\uffff\uffff'
print(ascii(u.strip('\uffff')), ascii(u.rstrip('\uffff')), u.count('\uffff'), ('\ud800' + '\uffff').find('\uffff'), ascii(('\ud800' + '\uffff').rstrip('\uffff')), ('\ud800' + '\udc00' == '\U00010000'), '\udc00' in ('\ud800' + '\udc00'))
print(u.rindex('\uffff'), ascii('\ud800'.rstrip('\ud800')), ascii(' \ud800 '.strip()), ascii('q\ud800'.removesuffix('\ud800')), ascii('\uffffq'.lstrip('\uffff')))
