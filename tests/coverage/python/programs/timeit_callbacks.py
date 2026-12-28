# Covers: stdlib.timeit
import timeit

calls = []

def setup():
    calls.append('setup')

def work():
    calls.append('work')

# A user timer can measure any monotonic quantity. Count completed actions
# in units of 32 to check the exact boundaries of setup and each trial.
def counter():
    return len(calls) / 32

print(timeit.timeit(work, setup, counter, number=3), calls)
print(timeit.repeat(work, setup, counter, repeat=3, number=2), calls)
t = timeit.Timer(work, setup, counter)
trials = []
print(t.autorange(lambda n, elapsed: trials.append((n, elapsed))))
print(trials, calls.count('setup'), calls.count('work'))
print(t.timeit(0), t.timeit(-2), t.repeat(0), calls.count('setup'))
print(timeit.timeit(work, number=10) >= 0, timeit.default_timer() >= 0, calls.count('work'))
print(timeit.Timer().timeit(2) >= 0)
for stmt, init in [(None, setup), (work, 5)]:
    try:
        timeit.Timer(stmt, init)
    except ValueError as e:
        print(str(e))
