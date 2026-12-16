import csv

for i in range(16):
    row = next(csv.reader([str(i) + ',"apple,pear","two ""quotes""",']))
    print(len(row), row[0], row[1], row[2], len(row[3]))
