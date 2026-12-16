import numpy as np


for label, helper in [('s_', np.s_), ('index_exp', np.index_exp)]:
    original = helper.maketuple
    for key in [2, None, [1, 2], (1, 2), ()]:
        result = helper[key]
        if original and not isinstance(key, tuple):
            print(label, isinstance(result, tuple), len(result), result[0] is key)
        else:
            print(label, result is key)
    for start, stop, step in [(None, None, None), (1, 7, 2),
                              (None, None, -1), (-100, 100, 3),
                              (1.5, 'stop', None)]:
        result = helper[start:stop:step]
        selected = result[0] if original else result
        print(label, selected.start, selected.stop, selected.step)
        if start != 1.5:
            print(selected.indices(8))
    for option in [False, True, 0, 1, '', 'yes', [], [1]]:
        helper.maketuple = option
        key = [3, 5]
        result = helper[key]
        print(label, bool(option), result[0] is key if option else result is key)
    helper.maketuple = original

for helper in [np.s_, np.index_exp]:
    key = helper[1:7:2, None, 3]
    print(key[0].start, key[0].stop, key[0].step, key[1], key[2])


class Bound:
    def __init__(self, value):
        self.value = value
        self.calls = 0

    def __index__(self):
        self.calls += 1
        return self.value


start = Bound(1)
stop = Bound(7)
stride = Bound(2)
selected = np.s_[start:stop:stride]
print(selected.start is start, selected.stop is stop, selected.step is stride)
print(start.calls, stop.calls, stride.calls)
print(selected.indices(8))
print(start.calls, stop.calls, stride.calls)
