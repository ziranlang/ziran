# Covers: stdlib.collections.abc.Coroutine.close stdlib.collections.abc.Coroutine.send stdlib.collections.abc.Coroutine.throw stdlib.collections.abc.Generator.close stdlib.collections.abc.Generator.send stdlib.collections.abc.Generator.throw
from collections import abc


class Sender:
    def __init__(self, ignore=False):
        self.ignore = ignore

    def throw(self, kind):
        print(kind.__name__)
        if not self.ignore:
            raise kind


for send, throw, close in ((abc.Generator.send, abc.Generator.throw, abc.Generator.close),
                           (abc.Coroutine.send, abc.Coroutine.throw, abc.Coroutine.close)):
    target = Sender()
    try:
        send(target, 1)
    except StopIteration as end:
        print(end.args)
    try:
        throw(target, ValueError('injected'))
    except ValueError as error:
        print(str(error))
    try:
        throw(target, KeyError, KeyError('value'))
    except KeyError as error:
        print(error.args)
    print(close(target))
    try:
        close(Sender(True))
    except RuntimeError as error:
        print(str(error))
