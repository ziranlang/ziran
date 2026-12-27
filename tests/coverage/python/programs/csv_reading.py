# Covers: stdlib.csv.Error stdlib.csv.QUOTE_NONE stdlib.csv.QUOTE_NONNUMERIC stdlib.csv.QUOTE_NOTNULL stdlib.csv.QUOTE_STRINGS stdlib.csv.reader
import csv

for mode in (csv.QUOTE_NONNUMERIC, csv.QUOTE_STRINGS, csv.QUOTE_NOTNULL):
    row = next(csv.reader(['1,2.5,,"4","",-2e2'], quoting=mode))
    print(row, [type(x).__name__ for x in row])
for lines in ([''], ['\n'], ['  '], ['    , "x"'], ['a,"b\nc",d'], ['a,\\,b'], ['a,"b'], ['a,"b"c'], ['a,b\nc,d']):
    try:
        r = csv.reader(lines, skipinitialspace=True, strict=True, escapechar='\\')
        print(list(r), r.line_num)
    except csv.Error as error:
        print(str(error), r.line_num)
print(list(csv.reader(['a;"b;d";e'], delimiter=';', quoting=csv.QUOTE_NONE)))
print(list(csv.reader(["x🍒'a🍒b'🍒'one''two'"], delimiter='🍒', quotechar="'")))
try:
    print(next(csv.reader(['bad'], quoting=csv.QUOTE_NONNUMERIC)))
except ValueError as error:
    print(type(error).__name__, str(error))
