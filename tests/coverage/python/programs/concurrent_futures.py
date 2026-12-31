# Covers: stdlib.concurrent
from concurrent import futures


result = futures.Future()
seen = []


def record(done):
    seen.append(('first', done.result()))
    done.add_done_callback(lambda f: seen.append(('inside', f.done())))


result.add_done_callback(record)
result.add_done_callback(lambda f: seen.append(('second', f.running())))
print(result.done(), result.running(), result.cancelled())
for read in (result.result, result.exception):
    try:
        read(timeout=0)
    except futures.TimeoutError as error:
        print(type(error).__name__, result.done())
print(result.set_running_or_notify_cancel(), result.running(), result.cancel())
result.set_result(41)
result.add_done_callback(lambda f: seen.append(('late', f.result())))
print(result.done(), result.exception(), result.cancel(), seen)
for change in (result.set_result, result.set_exception):
    try:
        change(None)
    except futures.InvalidStateError as error:
        print(str(error).split(':')[0], result.result())

failed = futures.Future()
problem = LookupError('failed')
failed.set_exception(problem)
try:
    failed.result()
except LookupError as error:
    print(error is problem, failed.exception() is error)

cancelled = futures.Future()
cancelled.add_done_callback(lambda f: seen.append(f.cancelled()))
print(cancelled.cancel(), cancelled.cancel(), cancelled.done(), seen[-1])
for read in (cancelled.result, cancelled.exception):
    try:
        read()
    except futures.CancelledError as error:
        print(type(error).__name__, error.args)
print(cancelled in futures.wait([cancelled], timeout=0).not_done)
print(cancelled.set_running_or_notify_cancel())
waiting = futures.Future()
items = [result, failed, cancelled, waiting, result]
for condition in (futures.ALL_COMPLETED, futures.FIRST_COMPLETED, futures.FIRST_EXCEPTION):
    finished = futures.wait(items, timeout=0, return_when=condition)
    print(len(finished.done), finished.not_done == {waiting})
print(set(futures.as_completed(items[:3] + [result])) == set(items[:3]))
try:
    list(futures.as_completed(items, timeout=0))
except TimeoutError as error:
    print(str(error))


later = [futures.Future() for _ in range(3)]
order = futures.as_completed([result] + later)
print(next(order).result())
for index in (2, 0, 1):
    later[index].set_result(index)
print([item.result() for item in order])


class Inline(futures.Executor):
    def submit(self, fn, /, *args, **kwargs):
        future = futures.Future()
        future.set_running_or_notify_cancel()
        try:
            value = fn(*args, **kwargs)
        except BaseException as error:
            future.set_exception(error)
        else:
            future.set_result(value)
        return future

    def shutdown(self, wait=True, *, cancel_futures=False):
        print('shutdown', wait, cancel_futures)


with Inline() as executor:
    print(list(executor.map(pow, [2, 3, 4], [3, 2])))
    values = executor.map(int, ['7', 'oops', '9'])
    print(next(values))
    try:
        next(values)
    except ValueError as error:
        print(type(error).__name__)
