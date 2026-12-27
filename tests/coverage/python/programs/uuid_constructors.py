# Covers: stdlib.uuid.Enum stdlib.uuid.SafeUUID stdlib.uuid.bytes_ stdlib.uuid.bytes_.capitalize stdlib.uuid.bytes_.center stdlib.uuid.bytes_.count stdlib.uuid.bytes_.decode stdlib.uuid.bytes_.endswith stdlib.uuid.bytes_.expandtabs stdlib.uuid.bytes_.find stdlib.uuid.bytes_.fromhex stdlib.uuid.bytes_.hex stdlib.uuid.bytes_.index stdlib.uuid.bytes_.isalnum stdlib.uuid.bytes_.isalpha stdlib.uuid.bytes_.isascii stdlib.uuid.bytes_.isdigit stdlib.uuid.bytes_.islower stdlib.uuid.bytes_.isspace stdlib.uuid.bytes_.istitle stdlib.uuid.bytes_.isupper stdlib.uuid.bytes_.join stdlib.uuid.bytes_.ljust stdlib.uuid.bytes_.lower stdlib.uuid.bytes_.lstrip stdlib.uuid.bytes_.maketrans stdlib.uuid.bytes_.partition stdlib.uuid.bytes_.removeprefix stdlib.uuid.bytes_.removesuffix stdlib.uuid.bytes_.replace stdlib.uuid.bytes_.rfind stdlib.uuid.bytes_.rindex stdlib.uuid.bytes_.rjust stdlib.uuid.bytes_.rpartition stdlib.uuid.bytes_.rsplit stdlib.uuid.bytes_.rstrip stdlib.uuid.bytes_.split stdlib.uuid.bytes_.splitlines stdlib.uuid.bytes_.startswith stdlib.uuid.bytes_.strip stdlib.uuid.bytes_.swapcase stdlib.uuid.bytes_.title stdlib.uuid.bytes_.translate stdlib.uuid.bytes_.upper stdlib.uuid.bytes_.zfill stdlib.uuid.int_ stdlib.uuid.int_.as_integer_ratio stdlib.uuid.int_.bit_count stdlib.uuid.int_.bit_length stdlib.uuid.int_.conjugate stdlib.uuid.int_.denominator stdlib.uuid.int_.from_bytes stdlib.uuid.int_.imag stdlib.uuid.int_.is_integer stdlib.uuid.int_.numerator stdlib.uuid.int_.real stdlib.uuid.int_.to_bytes
import enum
import typing
import uuid as u
from uuid import bytes_ as octets

print(u.Enum is enum.Enum, issubclass(u.SafeUUID, u.Enum), list(u.SafeUUID))
print(u.bytes_ is bytes, u.int_ is int)
value = u.UUID('6ba7b810-9dad-11d1-80b4-00c04fd430c8')
s = u.bytes_(value.bytes)
print(u.bytes_.hex(s), u.bytes_.fromhex(value.hex) == s, u.bytes_.decode(b'caf\xc3\xa9'))
print(u.bytes_.join(b'.', [b'a', b'b']), u.bytes_.expandtabs(b'a\tb', 4))
print(u.bytes_.translate(b'abc', u.bytes_.maketrans(b'ab', b'XY')))
s = b'Ada 123\ncab'
print(u.bytes_.capitalize(s), u.bytes_.lower(s), u.bytes_.upper(s), u.bytes_.swapcase(s), u.bytes_.title(s))
print(u.bytes_.center(s, 16), u.bytes_.ljust(s, 16), u.bytes_.rjust(s, 16), u.bytes_.zfill(s, 16))
print(u.bytes_.count(s, b'a'), u.bytes_.find(s, b'a'), u.bytes_.index(s, b'a'), u.bytes_.rfind(s, b'a'), u.bytes_.rindex(s, b'a'))
for part in (b'Bytes', b'xyz', b'42', b'\xff', b' ', s):
    print(u.bytes_.isalnum(part), u.bytes_.isalpha(part), u.bytes_.isascii(part), u.bytes_.isdigit(part))
    print(u.bytes_.islower(part), u.bytes_.isspace(part), u.bytes_.istitle(part), u.bytes_.isupper(part))
print(u.bytes_.split(s), u.bytes_.rsplit(s, None, 1), u.bytes_.splitlines(s))
print(u.bytes_.strip(s, b'Ab'), u.bytes_.lstrip(s, b'A'), u.bytes_.rstrip(s, b'b'))
print(u.bytes_.partition(s, b'a'), u.bytes_.rpartition(s, b'a'), u.bytes_.replace(s, b'cab', b'bus'))
print(u.bytes_.startswith(s, b'A'), u.bytes_.endswith(s, b'b'), u.bytes_.removeprefix(s, b'Ad'), u.bytes_.removesuffix(s, b'ab'))
n = u.int_(value.clock_seq_low)
print(u.int_.from_bytes(value.bytes[-2:], 'big'), u.int_.to_bytes(n, 2, 'big'))
print(u.int_.as_integer_ratio(n), u.int_.bit_count(n), u.int_.bit_length(n), u.int_.conjugate(n), u.int_.is_integer(n))
print(u.int_.real.__get__(n), u.int_.imag.__get__(n), u.int_.numerator.__get__(n), u.int_.denominator.__get__(n))

text = typing.Text
trim = text.strip
upper = octets.upper
print(trim('  hi '), upper(b'letters'))
print(list(map(text.title, ['abc', 'two words'])))
print(list(map(octets.hex, [b'a', b'b'])))
for call, value in ((trim, b'abc'), (upper, 'abc')):
    try:
        call(value)
    except TypeError as exc:
        print(str(exc))
