def show(name, f):
    try: r = repr(f())
    except Exception as e: r = type(e).__name__ + ": " + str(e)
    print(name, "=>", r)
def throw_throw():
    try:
        raise ValueError("first")
    finally:
        raise KeyError("second")
def return_throw():
    try:
        return 1
    finally:
        raise ValueError("late")
def throw_return():
    try:
        raise ValueError("lost")
    finally:
        return 2
def return_return():
    try:
        return 1
    finally:
        return 2
def loop_break():
    done = []
    for i in range(3):
        try:
            done.append(i)
            raise ValueError("lost")
        finally:
            break
    return done
def loop_continue():
    done = []
    for i in range(3):
        try:
            done.append(i)
            if i == 1: raise ValueError("lost")
        finally:
            continue
    return done
def break_through():
    done = []
    for i in range(3):
        try:
            if i == 1: break
        finally:
            done.append(i)
    return done
def nested():
    done = []
    try:
        try:
            raise ValueError("a")
        finally:
            done.append("inner")
            try:
                raise KeyError("b")
            except KeyError:
                done.append("caught")
    except ValueError as e:
        done.append(str(e))
    finally:
        done.append("outer")
    return done
def handler_throw():
    done = []
    try:
        try:
            raise ValueError("a")
        except ValueError:
            raise TypeError("b")
        finally:
            done.append("finally")
    except TypeError as e:
        done.append(str(e))
    return done
def caught_throw():
    try:
        throw_throw()
    except KeyError as e:
        return repr(e)
def numbers(log):
    try:
        yield 1
        yield 2
    finally:
        log.append("closed")
def generator_break():
    log = []
    for n in numbers(log):
        log.append(n)
    return log
def generator_close():
    log = []
    g = numbers(log)
    log.append(next(g))
    g.close()
    return log
show("throw_throw", throw_throw)
show("return_throw", return_throw)
show("throw_return", throw_return)
show("return_return", return_return)
show("loop_break", loop_break)
show("loop_continue", loop_continue)
show("break_through", break_through)
show("nested", nested)
show("handler_throw", handler_throw)
show("caught_throw", caught_throw)
show("generator_break", generator_break)
show("generator_close", generator_close)
