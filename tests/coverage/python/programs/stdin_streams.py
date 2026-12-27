# Covers: stdlib.sys.stdin builtin.input stdlib.io.StringIO
# Stdin: "café 🐍\n\n42\nlast"
import io
import sys

standard = sys.stdin
print(standard is sys.__stdin__, standard.name, standard.mode, standard.encoding)
print(standard.readable(), standard.writable(), standard.closed, standard.fileno())
print(repr(standard.readline()))
print(repr(input('blank: ')))
sys.stdin = io.StringIO('redirected\nΔ')
try:
    print(sys.stdin is standard, standard is sys.__stdin__)
    print(repr(input('one: ')), repr(input('two: ')))
    try:
        input('end: ')
    except EOFError as error:
        print(str(error))
    sys.stdin = None
    try:
        input()
    except RuntimeError as error:
        print(str(error))
finally:
    sys.stdin = standard
print(repr(input('number: ')), repr(sys.stdin.read()), repr(sys.stdin.readline()))
