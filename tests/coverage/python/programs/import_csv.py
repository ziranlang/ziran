# Covers: stdlib.csv
# Calls: stdlib.csv.reader
import csv

reader = csv.reader(['id,name\r\n', '1,"Ziran, ZX"\n', '2,"first\n', 'second"\n', '', '3,"a""b"'])
print(next(reader), reader.line_num)
print(list(reader), reader.line_num)
print(list(csv.reader(['a;b;', '7;8;9'], delimiter=';')))
