# Covers: stdlib._collections_abc
from _collections_abc import Sequence, Mapping, MutableSequence

class Samples(Sequence):
    def __init__(self, data):
        self.data = data

    def __getitem__(self, key):
        return self.data[key]

    def __len__(self):
        return len(self.data)

seq = Samples([4, 8, 4, 2])
print(list(seq), list(reversed(seq)), 8 in seq, seq.index(4, -3), seq.count(4))
print(sorted(Sequence.__abstractmethods__), sorted(MutableSequence.__abstractmethods__))
try:
    seq.index(3)
except ValueError as error:
    print(type(error).__name__)

class Table(Mapping):
    def __init__(self):
        self.data = {'a': 1, 'b': 2}

    def __len__(self):
        return len(self.data)

    def __iter__(self):
        return iter(self.data)

    def __getitem__(self, key):
        return self.data[key]

table = Table()
print(list(table.keys()), list(table.items()), list(table.values()))
print(table.get('a'), table.get('z', 7), 'b' in table, 'c' in table)
