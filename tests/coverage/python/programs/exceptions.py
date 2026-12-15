# Covers: Try Raise Assert builtin.ZeroDivisionError builtin.AssertionError builtin.str
for x in [0, 1, 2, 3]:
    try:
        assert x != 1, 'one'
        if x == 2:
            raise ValueError('two')
        print(6 // x)
    except ZeroDivisionError:
        print('zero')
    except (AssertionError, ValueError) as error:
        print(str(error))
    else:
        print('done')
    finally:
        print('finally', x)
