# Covers: stdlib.string.ascii_letters stdlib.string.ascii_lowercase stdlib.string.ascii_uppercase stdlib.string.digits stdlib.string.hexdigits stdlib.string.octdigits stdlib.string.printable stdlib.string.punctuation stdlib.string.whitespace
import string

print(string.ascii_letters, string.ascii_lowercase, string.ascii_uppercase)
print(string.digits, string.hexdigits, string.octdigits, string.punctuation)
print(repr(string.whitespace), repr(string.printable))
print(string.ascii_letters == string.ascii_lowercase + string.ascii_uppercase)
print(string.printable == string.digits + string.ascii_letters + string.punctuation + string.whitespace)
print(''.join(c for c in 'a5f;-xF' if c in string.hexdigits))
