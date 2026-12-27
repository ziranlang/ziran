# Covers: stdlib.csv.DictReader stdlib.csv.Error stdlib.csv.QUOTE_NONNUMERIC stdlib.csv.Sniffer stdlib.csv.reader stdlib.csv.writer
import csv
import io

for cell in ('1_234.5', '-2e-2', '  ', 'nan', '+inf', '-Infinity', 'bad', '0x20', ' +5 ', '1_'):
    try:
        print(repr(cell), next(csv.reader([cell], quoting=csv.QUOTE_NONNUMERIC)))
    except ValueError as error:
        print(str(error))
for data in (['x\\', 'y,z'], ['a\\\n', 'b,c'], ['x\\'], ['"x'], ['"a"', 'b'], ['"a""b",z']):
    print(list(csv.reader(data, escapechar='\\')))
r = csv.DictReader(['"id","weight"', '2,0.25', '3,6'], quoting=csv.QUOTE_NONNUMERIC)
print(r.line_num, r.fieldnames, r.line_num, list(r))
for sample in ("'id';'name'\n'1';'It''s here'\n", 'a:b:c\n1:2:3\n', 'a,b\n1+2j,2\n4+3j,3\n', 'a|b\n1|2\n', 'abc'):
    sniffer = csv.Sniffer()
    d = sniffer.sniff(sample)
    print(repr(d.delimiter), repr(d.quotechar), d.doublequote, sniffer.has_header(sample))
stream = io.StringIO()
w = csv.writer(stream, quotechar="'", doublequote=False, escapechar='\\', delimiter='|')
print(w.writerow([False, 1.0, None, "can't", 'x|y', '🍇']), repr(stream.getvalue()))
try:
    print(csv.writer(io.StringIO(), quoting=csv.QUOTE_NONNUMERIC, doublequote=False).writerow(['a"']))
except csv.Error as error:
    print(str(error))
