# Covers: stdlib.csv.DictReader stdlib.csv.DictWriter stdlib.csv.Error stdlib.csv.field_size_limit stdlib.csv.reader stdlib.csv.register_dialect stdlib.csv.unregister_dialect stdlib.csv.writer
import csv
import io

for options in ({'delimiter': ''}, {'delimiter': 'xx'}, {'delimiter': None}, {'delimiter': '\n'},
                {'delimiter': '"'}, {'escapechar': ','}, {'escapechar': '"'}, {'quotechar': '\r'},
                {'lineterminator': None}, {'quotechar': ''}, {'escapechar': ''}, {'quoting': 6},
                {'quoting': None}, {'quotechar': None, 'quoting': 0}, {'bad': 5}):
    try:
        print(list(csv.reader(['ab'], **options)))
    except (TypeError, ValueError) as error:
        print(type(error).__name__, str(error))
print(next(csv.reader(['x,"test"'], quotechar=None)))
try:
    print(next(csv.reader([b'aa'])))
except csv.Error as exc:
    print(str(exc))
for val in (0, 1, 2):
    old = csv.field_size_limit(val)
    try:
        print(next(csv.reader(['🍇,x'])))
    except csv.Error as exc:
        print(str(exc))
    csv.field_size_limit(old)
r = csv.DictReader(['1,2', '3,4'])
r.fieldnames = ['x', 'y']
print(r.line_num, next(r), r.line_num)
print(csv.DictReader([]).fieldnames)
try:
    csv.DictWriter(io.StringIO(), ['name'], extrasaction='other')
except ValueError as exc:
    print(str(exc))
a = csv.reader(['a|b'], 'excel')
csv.register_dialect('excel', delimiter='|')
print(list(a), list(csv.reader(['a|b'], 'excel')), list(csv.reader(['a|b'])))
csv.unregister_dialect('excel')
print(list(csv.reader(['a,b'])))
stream = io.StringIO()
print(csv.writer(stream).writerow(['']), repr(stream.getvalue()))
