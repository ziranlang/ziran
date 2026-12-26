# Covers: builtin.bytearray.append builtin.bytearray.capitalize builtin.bytearray.center builtin.bytearray.clear builtin.bytearray.copy builtin.bytearray.count builtin.bytearray.decode builtin.bytearray.endswith builtin.bytearray.expandtabs builtin.bytearray.extend builtin.bytearray.find builtin.bytearray.fromhex builtin.bytearray.hex builtin.bytearray.index builtin.bytearray.insert builtin.bytearray.isalnum builtin.bytearray.isalpha builtin.bytearray.isascii builtin.bytearray.isdigit builtin.bytearray.islower builtin.bytearray.isspace builtin.bytearray.istitle builtin.bytearray.isupper builtin.bytearray.join builtin.bytearray.ljust builtin.bytearray.lower builtin.bytearray.lstrip builtin.bytearray.maketrans builtin.bytearray.partition builtin.bytearray.pop builtin.bytearray.remove builtin.bytearray.removeprefix builtin.bytearray.removesuffix builtin.bytearray.replace builtin.bytearray.reverse builtin.bytearray.rfind builtin.bytearray.rindex builtin.bytearray.rjust builtin.bytearray.rpartition builtin.bytearray.rsplit builtin.bytearray.rstrip builtin.bytearray.split builtin.bytearray.splitlines builtin.bytearray.startswith builtin.bytearray.strip builtin.bytearray.swapcase builtin.bytearray.title builtin.bytearray.translate builtin.bytearray.upper builtin.bytearray.zfill
"""Compare in-place updates and new values from mutable binary sequences."""
a = bytearray.fromhex('41 62 63 20 44 65 66')
print(bytearray.hex(a), bytearray.decode(a))
print(bytearray.capitalize(a), bytearray.lower(a), bytearray.upper(a), bytearray.title(a), bytearray.swapcase(a))
print(bytearray.isascii(a), bytearray.istitle(a), bytearray.islower(a), bytearray.isupper(a))
print(bytearray.isalpha(a), bytearray.isalnum(a), bytearray.isdigit(bytearray(b'1')), bytearray.isspace(a[3:4]))
print(bytearray.center(a, 11), bytearray.ljust(a, 9, b'.'), bytearray.rjust(a, 9, b'.'), bytearray.zfill(a, 9))
print(bytearray.expandtabs(bytearray(b'a\tb'), 2), bytearray.strip(a, b'Af'))
print(bytearray.lstrip(a, b'Ab'), bytearray.rstrip(a, b'ef'))
print(bytearray.startswith(a, b'Abc'), bytearray.endswith(a, b'Def'))
print(bytearray.removeprefix(a, b'Ab'), bytearray.removesuffix(a, b'ef'))
print(bytearray.count(a, b'e'), bytearray.index(a, b'D'), bytearray.rindex(a, b'b'))
print(bytearray.find(a, b'?'), bytearray.rfind(a, b' '), bytearray.replace(a, b' ', b'::'))
print(bytearray.partition(a, b' '), bytearray.rpartition(a, b' '))
print(bytearray.split(a), bytearray.rsplit(a), bytearray.splitlines(a + b'\nnext'))
print(bytearray.join(bytearray(b'/'), (a, a)))
print(bytearray.translate(a, bytearray.maketrans(b'AD', b'14'), b' '))
original = bytearray.copy(a)
bytearray.append(a, 33)
bytearray.extend(a, b'++')
bytearray.insert(a, 0, 42)
print(a, bytearray.pop(a), original)
bytearray.remove(a, 42)
bytearray.reverse(a)
print(a)
bytearray.clear(a)
print(a, original)
a = bytearray(b'pq')
a.extend(a)
a.extend([33, 120])
a.insert(-2, 0)
print(a.pop(-3), a)
with memoryview(a) as live:
    a.reverse()
    print(live.tobytes(), a.copy())
    for operation in (lambda: a.clear(), lambda: a.extend(b'z'), lambda: a.pop(),
                      lambda: a.insert(0, 2), lambda: a.remove(120)):
        try:
            operation()
        except BufferError as error:
            print(str(error), a)
for operation in (lambda: a.pop(100), lambda: a.remove(42), lambda: a.extend([1, 300]),
                  lambda: a.insert(0, -1), lambda: bytearray().pop()):
    try:
        operation()
    except (ValueError, IndexError) as error:
        print(str(error), a)
