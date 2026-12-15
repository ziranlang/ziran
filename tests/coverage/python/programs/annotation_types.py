# Covers: Subscript BitOr builtin.isinstance builtin.issubclass
values: list[int] = [1, 2]


def describe(x: int, /, y: str, *args: int, flag: bool, **kw: str) -> bool:
    return flag


def lookup(data: list[int], flags: dict[str, bool]) -> str | None:
    return 'hello' if flags['enabled'] else None


print(describe.__annotations__)
print(lookup(values, {'enabled': True}), lookup.__annotations__)
print(__annotations__['values'].__origin__ is list)
print(lookup.__annotations__['flags'].__args__[1] is bool)
print(lookup.__annotations__['return'].__args__[0] is str)
print(list[int], list[int] == list[int], list[int] != list[bool])
print(dict[str, list[int]], int | str | None, int | str == str | int)
print(isinstance(3, int | str), issubclass(bool, str | int))
print(3 | 5, sorted({1} | {2}), {'a': 1} | {'a': 3, 'b': 4})
