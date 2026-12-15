# Covers: With builtin.ValueError
class Record:
    def __enter__(self):
        return self

    def __exit__(self, kind, error, trace):
        print(kind is ValueError, type(error) is kind, str(error))
        return kind is ValueError


try:
    with Record():
        raise ValueError('handled')
except ValueError:
    print('not handled')
