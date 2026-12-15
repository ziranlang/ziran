# Covers: builtin.Exception builtin.KeyError builtin.IndexError builtin.StopIteration
for operation in [lambda: {}['absent'], lambda: [0][1], lambda: next(iter([]))]:
    try:
        operation()
    except KeyError:
        print('key')
    except IndexError:
        print('index')
    except StopIteration:
        print('end')
    except Exception:
        print('unexpected')
