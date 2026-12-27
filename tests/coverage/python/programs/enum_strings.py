# Covers: stdlib.enum.StrEnum stdlib.enum.StrEnum.capitalize stdlib.enum.StrEnum.casefold stdlib.enum.StrEnum.center stdlib.enum.StrEnum.count stdlib.enum.StrEnum.encode stdlib.enum.StrEnum.endswith stdlib.enum.StrEnum.expandtabs stdlib.enum.StrEnum.find stdlib.enum.StrEnum.format stdlib.enum.StrEnum.format_map stdlib.enum.StrEnum.index stdlib.enum.StrEnum.isalnum stdlib.enum.StrEnum.isalpha stdlib.enum.StrEnum.isascii stdlib.enum.StrEnum.isdecimal stdlib.enum.StrEnum.isdigit stdlib.enum.StrEnum.isidentifier stdlib.enum.StrEnum.islower stdlib.enum.StrEnum.isnumeric stdlib.enum.StrEnum.isprintable stdlib.enum.StrEnum.isspace stdlib.enum.StrEnum.istitle stdlib.enum.StrEnum.isupper stdlib.enum.StrEnum.join stdlib.enum.StrEnum.ljust stdlib.enum.StrEnum.lower stdlib.enum.StrEnum.lstrip stdlib.enum.StrEnum.maketrans stdlib.enum.StrEnum.partition stdlib.enum.StrEnum.removeprefix stdlib.enum.StrEnum.removesuffix stdlib.enum.StrEnum.replace stdlib.enum.StrEnum.rfind stdlib.enum.StrEnum.rindex stdlib.enum.StrEnum.rjust stdlib.enum.StrEnum.rpartition stdlib.enum.StrEnum.rsplit stdlib.enum.StrEnum.rstrip stdlib.enum.StrEnum.split stdlib.enum.StrEnum.splitlines stdlib.enum.StrEnum.startswith stdlib.enum.StrEnum.strip stdlib.enum.StrEnum.swapcase stdlib.enum.StrEnum.title stdlib.enum.StrEnum.translate stdlib.enum.StrEnum.upper stdlib.enum.StrEnum.zfill
import enum as e


class Word(e.StrEnum):
    SAMPLE = 'Abc xy\tß'


w = Word.SAMPLE
print(e.StrEnum.capitalize(w), e.StrEnum.casefold(w), e.StrEnum.lower(w), e.StrEnum.upper(w))
print(e.StrEnum.swapcase(w), e.StrEnum.title(w), e.StrEnum.center(w, 11), e.StrEnum.zfill(w, 11))
print(e.StrEnum.ljust(w, 10), e.StrEnum.rjust(w, 10), e.StrEnum.expandtabs(w, 3))
print(e.StrEnum.count(w, 'x'), e.StrEnum.find(w, 'x'), e.StrEnum.rfind(w, 'y'))
print(e.StrEnum.index(w, 'x'), e.StrEnum.rindex(w, 'y'))
print(e.StrEnum.isalnum(w), e.StrEnum.isalpha(w), e.StrEnum.isascii(w), e.StrEnum.isdecimal(w))
print(e.StrEnum.isdigit(w), e.StrEnum.isidentifier(w), e.StrEnum.islower(w), e.StrEnum.isnumeric(w))
print(e.StrEnum.isprintable(w), e.StrEnum.isspace(w), e.StrEnum.istitle(w), e.StrEnum.isupper(w))
print(e.StrEnum.startswith(w, 'A'), e.StrEnum.endswith(w, 'ß'), e.StrEnum.replace(w, 'x', 'X'))
print(e.StrEnum.join(w, ('A', 'B')), e.StrEnum.format(w), e.StrEnum.format_map(w, {}), e.StrEnum.encode(w))
print(e.StrEnum.partition(w, ' '), e.StrEnum.rpartition(w, '\t'), e.StrEnum.splitlines(w))
print(e.StrEnum.split(w), e.StrEnum.rsplit(w, None, 1))
print(e.StrEnum.strip(w, 'Aß'), e.StrEnum.lstrip(w, 'A'), e.StrEnum.rstrip(w, 'ß'))
print(e.StrEnum.removeprefix(w, 'Ab'), e.StrEnum.removesuffix(w, 'ß'))
table = e.StrEnum.maketrans('Ax', 'aX')
print(table[65], table[120], e.StrEnum.translate(w, table))
