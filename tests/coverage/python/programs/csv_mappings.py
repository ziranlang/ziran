# Covers: stdlib.csv.DictReader stdlib.csv.DictReader.fieldnames stdlib.csv.DictWriter stdlib.csv.DictWriter.writeheader stdlib.csv.DictWriter.writerow stdlib.csv.DictWriter.writerows
import csv
import io

r = csv.DictReader(['name,cost', 'pear,3', '', 'apple,5,extra', 'berry'], restkey='more', restval='?')
print(csv.DictReader.fieldnames.__get__(r), r.line_num)
print(next(r), r.line_num, list(r), r.line_num)
r = csv.DictReader(['1;2', '3;4'], ('left', 'right'), delimiter=';')
print(r.fieldnames, list(r))
out = io.StringIO()
w = csv.DictWriter(out, ['name', 'cost'], restval='-', dialect='unix')
print(csv.DictWriter.writeheader(w))
print(csv.DictWriter.writerow(w, {'name': 'pear', 'cost': 5}))
print(csv.DictWriter.writerows(w, [{'cost': 2}, {'name': 'tea'}]))
try:
    w.writerow({'price': 3})
except ValueError as error:
    print(str(error))
print(repr(out.getvalue()))
w = csv.DictWriter(out, ['name', 'cost'], extrasaction='ignore')
print(w.writerow({'cost': 2, 'extra': 4, 'name': 'lime'}), repr(out.getvalue()))
