import csv

rows = list(csv.reader(['city,region', '"Lima, Peru",PE']))
print(rows[1][0])
for row in rows:
    print("|".join(row))
