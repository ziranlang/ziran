# Covers: stdlib.csv.Dialect stdlib.csv.Dialect.delimiter stdlib.csv.Dialect.doublequote stdlib.csv.Dialect.escapechar stdlib.csv.Dialect.lineterminator stdlib.csv.Dialect.quotechar stdlib.csv.Dialect.quoting stdlib.csv.Dialect.skipinitialspace stdlib.csv.Error stdlib.csv.excel stdlib.csv.excel.delimiter stdlib.csv.excel.doublequote stdlib.csv.excel.escapechar stdlib.csv.excel.lineterminator stdlib.csv.excel.quotechar stdlib.csv.excel.quoting stdlib.csv.excel.skipinitialspace stdlib.csv.excel_tab stdlib.csv.excel_tab.delimiter stdlib.csv.excel_tab.doublequote stdlib.csv.excel_tab.escapechar stdlib.csv.excel_tab.lineterminator stdlib.csv.excel_tab.quotechar stdlib.csv.excel_tab.quoting stdlib.csv.excel_tab.skipinitialspace stdlib.csv.unix_dialect stdlib.csv.unix_dialect.delimiter stdlib.csv.unix_dialect.doublequote stdlib.csv.unix_dialect.escapechar stdlib.csv.unix_dialect.lineterminator stdlib.csv.unix_dialect.quotechar stdlib.csv.unix_dialect.quoting stdlib.csv.unix_dialect.skipinitialspace
import csv

print(csv.Dialect.delimiter, csv.Dialect.quotechar, csv.Dialect.escapechar, csv.Dialect.doublequote,
      csv.Dialect.skipinitialspace, csv.Dialect.lineterminator, csv.Dialect.quoting)
print(csv.excel.delimiter, csv.excel.quotechar, csv.excel.escapechar, csv.excel.doublequote,
      csv.excel.skipinitialspace, repr(csv.excel.lineterminator), csv.excel.quoting)
print(repr(csv.excel_tab.delimiter), csv.excel_tab.quotechar, csv.excel_tab.escapechar, csv.excel_tab.doublequote,
      csv.excel_tab.skipinitialspace, repr(csv.excel_tab.lineterminator), csv.excel_tab.quoting)
print(csv.unix_dialect.delimiter, csv.unix_dialect.quotechar, csv.unix_dialect.escapechar, csv.unix_dialect.doublequote,
      csv.unix_dialect.skipinitialspace, repr(csv.unix_dialect.lineterminator), csv.unix_dialect.quoting)
for cls in (csv.Dialect, csv.excel, csv.excel_tab, csv.unix_dialect):
    try:
        instance = cls()
        print(cls.__name__, isinstance(instance, csv.Dialect), repr(instance.delimiter), instance.quoting)
    except csv.Error as error:
        print(type(error).__name__, str(error))
print(list(csv.reader(['abc\tdef'], csv.excel_tab)))
