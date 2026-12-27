# Covers: builtin.BlockingIOError builtin.OSError
for factory in (BlockingIOError, OSError):
    for value in (0, 1, -1, -2, True, 1.5, None, 'file.txt', 2**70):
        try:
            exc = factory(11, 'busy', value)
            print(type(exc).__name__, exc.args, exc.filename, getattr(exc, 'characters_written', None))
        except (TypeError, OverflowError, ValueError) as error:
            print(type(error).__name__, str(error))


class Size:
    def __index__(self):
        return 12


for size in (Size(), 2**63 - 1, -(2**63), -(2**63) - 1):
    try:
        exc = BlockingIOError(11, 'busy', size)
        print(exc.args[2] is size, exc.filename, exc.characters_written)
    except ValueError as error:
        print(type(error).__name__, str(error))
