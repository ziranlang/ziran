# Covers: stdlib.csv.Error stdlib.csv.Error.add_note stdlib.csv.Error.args stdlib.csv.Error.with_traceback stdlib.csv.field_size_limit stdlib.csv.get_dialect stdlib.csv.list_dialects stdlib.csv.register_dialect stdlib.csv.unregister_dialect
import csv

print(csv.list_dialects())
for name in csv.list_dialects():
    d = csv.get_dialect(name)
    print(name, repr(d.delimiter), repr(d.quotechar), d.doublequote, d.escapechar,
          repr(d.lineterminator), d.quoting, d.skipinitialspace, d.strict)
print(csv.register_dialect('pipe', 'unix', delimiter='|', skipinitialspace=True))
print(csv.list_dialects(), list(csv.reader(['a|  b|"c|d"'], 'pipe')))
print(csv.unregister_dialect('pipe'), csv.list_dialects())
try:
    csv.get_dialect('pipe')
except csv.Error as exc:
    print(csv.Error.args.__get__(exc), csv.Error.with_traceback(exc, None) is exc)
    print(csv.Error.add_note(exc, 'not registered'), exc.__notes__)
limit = csv.field_size_limit()
print(csv.field_size_limit(4), csv.field_size_limit())
try:
    print(list(csv.reader(['a,12345'])))
except csv.Error as exc:
    print(str(exc))
print(csv.field_size_limit(limit))
