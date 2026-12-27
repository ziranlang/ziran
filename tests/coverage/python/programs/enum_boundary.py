# Covers: stdlib.enum.CONFORM stdlib.enum.CONTINUOUS stdlib.enum.EJECT stdlib.enum.EnumCheck stdlib.enum.EnumCheck.CONTINUOUS stdlib.enum.EnumCheck.NAMED_FLAGS stdlib.enum.EnumCheck.UNIQUE stdlib.enum.Flag stdlib.enum.FlagBoundary stdlib.enum.FlagBoundary.CONFORM stdlib.enum.FlagBoundary.EJECT stdlib.enum.FlagBoundary.KEEP stdlib.enum.FlagBoundary.STRICT stdlib.enum.IntFlag stdlib.enum.KEEP stdlib.enum.NAMED_FLAGS stdlib.enum.STRICT stdlib.enum.UNIQUE
# Calls: stdlib.enum.EnumCheck.capitalize stdlib.enum.EnumCheck.casefold stdlib.enum.EnumCheck.center stdlib.enum.EnumCheck.count stdlib.enum.EnumCheck.encode stdlib.enum.EnumCheck.endswith stdlib.enum.EnumCheck.expandtabs stdlib.enum.EnumCheck.find stdlib.enum.EnumCheck.format stdlib.enum.EnumCheck.format_map stdlib.enum.EnumCheck.index stdlib.enum.EnumCheck.isalnum stdlib.enum.EnumCheck.isalpha stdlib.enum.EnumCheck.isascii stdlib.enum.EnumCheck.isdecimal stdlib.enum.EnumCheck.isdigit stdlib.enum.EnumCheck.isidentifier stdlib.enum.EnumCheck.islower stdlib.enum.EnumCheck.isnumeric stdlib.enum.EnumCheck.isprintable stdlib.enum.EnumCheck.isspace stdlib.enum.EnumCheck.istitle stdlib.enum.EnumCheck.isupper stdlib.enum.EnumCheck.join stdlib.enum.EnumCheck.ljust stdlib.enum.EnumCheck.lower stdlib.enum.EnumCheck.lstrip stdlib.enum.EnumCheck.maketrans stdlib.enum.EnumCheck.partition stdlib.enum.EnumCheck.removeprefix stdlib.enum.EnumCheck.removesuffix stdlib.enum.EnumCheck.replace stdlib.enum.EnumCheck.rfind stdlib.enum.EnumCheck.rindex stdlib.enum.EnumCheck.rjust stdlib.enum.EnumCheck.rpartition stdlib.enum.EnumCheck.rsplit stdlib.enum.EnumCheck.rstrip stdlib.enum.EnumCheck.split stdlib.enum.EnumCheck.splitlines stdlib.enum.EnumCheck.startswith stdlib.enum.EnumCheck.strip stdlib.enum.EnumCheck.swapcase stdlib.enum.EnumCheck.title stdlib.enum.EnumCheck.translate stdlib.enum.EnumCheck.upper stdlib.enum.EnumCheck.zfill stdlib.enum.FlagBoundary.capitalize stdlib.enum.FlagBoundary.casefold stdlib.enum.FlagBoundary.center stdlib.enum.FlagBoundary.count stdlib.enum.FlagBoundary.encode stdlib.enum.FlagBoundary.endswith stdlib.enum.FlagBoundary.expandtabs stdlib.enum.FlagBoundary.find stdlib.enum.FlagBoundary.format stdlib.enum.FlagBoundary.format_map stdlib.enum.FlagBoundary.index stdlib.enum.FlagBoundary.isalnum stdlib.enum.FlagBoundary.isalpha stdlib.enum.FlagBoundary.isascii stdlib.enum.FlagBoundary.isdecimal stdlib.enum.FlagBoundary.isdigit stdlib.enum.FlagBoundary.isidentifier stdlib.enum.FlagBoundary.islower stdlib.enum.FlagBoundary.isnumeric stdlib.enum.FlagBoundary.isprintable stdlib.enum.FlagBoundary.isspace stdlib.enum.FlagBoundary.istitle stdlib.enum.FlagBoundary.isupper stdlib.enum.FlagBoundary.join stdlib.enum.FlagBoundary.ljust stdlib.enum.FlagBoundary.lower stdlib.enum.FlagBoundary.lstrip stdlib.enum.FlagBoundary.maketrans stdlib.enum.FlagBoundary.partition stdlib.enum.FlagBoundary.removeprefix stdlib.enum.FlagBoundary.removesuffix stdlib.enum.FlagBoundary.replace stdlib.enum.FlagBoundary.rfind stdlib.enum.FlagBoundary.rindex stdlib.enum.FlagBoundary.rjust stdlib.enum.FlagBoundary.rpartition stdlib.enum.FlagBoundary.rsplit stdlib.enum.FlagBoundary.rstrip stdlib.enum.FlagBoundary.split stdlib.enum.FlagBoundary.splitlines stdlib.enum.FlagBoundary.startswith stdlib.enum.FlagBoundary.strip stdlib.enum.FlagBoundary.swapcase stdlib.enum.FlagBoundary.title stdlib.enum.FlagBoundary.translate stdlib.enum.FlagBoundary.upper stdlib.enum.FlagBoundary.zfill
import enum as e

for value in (e.FlagBoundary.STRICT, e.FlagBoundary.CONFORM, e.FlagBoundary.EJECT,
              e.FlagBoundary.KEEP, e.EnumCheck.UNIQUE, e.EnumCheck.CONTINUOUS, e.EnumCheck.NAMED_FLAGS):
    print(value.name, value.value, str(value), repr(value))
print(e.STRICT is e.FlagBoundary.STRICT, e.CONFORM is e.FlagBoundary.CONFORM,
      e.EJECT is e.FlagBoundary.EJECT, e.KEEP is e.FlagBoundary.KEEP)
print(e.UNIQUE is e.EnumCheck.UNIQUE, e.CONTINUOUS is e.EnumCheck.CONTINUOUS,
      e.NAMED_FLAGS is e.EnumCheck.NAMED_FLAGS)
for value in (e.STRICT, e.UNIQUE):
    print(value.capitalize(), value.casefold(), value.lower(), value.upper(), value.swapcase(), value.title())
    print(value.center(17), value.ljust(20), value.rjust(20), value.zfill(17))
    print(value.count('i'), value.find('i'), value.index(value[1]), value.rfind('i'), value.rindex(value[1]))
    print(value.isalnum(), value.isalpha(), value.isascii(), value.isdecimal(), value.isdigit(), value.isidentifier())
    print(value.islower(), value.isnumeric(), value.isprintable(), value.isspace(), value.istitle(), value.isupper())
    print(value.startswith('s'), value.endswith('t'), value.replace('i', 'I'), value.join(('a', 'b')))
    print(value.format(1), value.format_map({'a': 1}), value.expandtabs(2), value.encode('ascii'))
    print(value.partition('i'), value.rpartition('i'), value.split('i'), value.rsplit('i'), value.splitlines())
    print(value.strip('st'), value.lstrip('s'), value.rstrip('t'), value.removeprefix('s'), value.removesuffix('t'))
    table = value.maketrans('it', 'XY')
    print(table[105], table[116], value.translate(table))


class Keep(e.IntFlag, boundary=e.KEEP):
    READ = 1
    WRITE = 2


class Drop(e.Flag, boundary=e.CONFORM):
    READ = 1
    WRITE = 2


class Eject(e.Flag, boundary=e.EJECT):
    READ = 1
    WRITE = 2


print(Keep(5).value, Drop(5).value, Eject(5))
