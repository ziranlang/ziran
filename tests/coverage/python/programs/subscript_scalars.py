# Covers: Subscript builtin.TypeError
for value in (5, 1.5, True, None, 1 << 75):
    try:
        print(value[0])
    except TypeError as error:
        print(str(error))
