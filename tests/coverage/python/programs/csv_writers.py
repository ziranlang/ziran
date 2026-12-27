# Covers: stdlib.csv.Error stdlib.csv.QUOTE_ALL stdlib.csv.QUOTE_MINIMAL stdlib.csv.QUOTE_NONE stdlib.csv.QUOTE_NONNUMERIC stdlib.csv.QUOTE_NOTNULL stdlib.csv.QUOTE_STRINGS stdlib.csv.list_dialects stdlib.csv.writer
import csv
import io

for mode in (csv.QUOTE_MINIMAL, csv.QUOTE_ALL, csv.QUOTE_NONNUMERIC,
             csv.QUOTE_NONE, csv.QUOTE_STRINGS, csv.QUOTE_NOTNULL):
    out = io.StringIO()
    writer = csv.writer(out, quoting=mode, delimiter=';', escapechar='\\', lineterminator='\n')
    print(mode, writer.writerow([None, '', 'a;b', 'say "hi"', 'a\\b', 'line\n2', 42, True]))
    print(writer.writerows([['three', 3], [], ['one']]), repr(out.getvalue()))
for values in ([None], [''], ['"'], ['a,b']):
    try:
        out = io.StringIO()
        print(csv.writer(out, quoting=csv.QUOTE_NONE).writerow(values), repr(out.getvalue()))
    except csv.Error as error:
        print(type(error).__name__, str(error))
for name in csv.list_dialects():
    out = io.StringIO()
    writer = csv.writer(out, name)
    writer.writerows([['a', 'b'], ['c,d', 'e\tf'], ['left\nright', '"']])
    print(name, repr(out.getvalue()), list(csv.reader(io.StringIO(out.getvalue()), name)))
