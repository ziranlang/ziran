# Covers: stdlib.csv.reader stdlib.csv.field_size_limit stdlib.csv.register_dialect stdlib.csv.unregister_dialect stdlib.csv.get_dialect stdlib.csv.Error
import csv


def scan(lines, **options):
    stream = csv.reader(lines, **options)
    try:
        print(list(stream), stream.line_num)
    except csv.Error as error:
        print(str(error), stream.line_num)


scan(['one,"two\r\n', 'three","four""five",,☃\r\n', '\n', 'last'])
scan(['a\\,b,c\\', 'd,"x\\"y"'], escapechar='\\')
scan(['🍒🍓🍒🌱🍒🍒🍒🌱  🍓🌱  '], delimiter='🌱', quotechar='🍒', skipinitialspace=True)
scan(['a,\0,b,', 'x,"",\\,'], escapechar='\\')
scan(['"ab"xx,c', 'd,"e"f'], doublequote=False)
scan(['"a', 'b"', 'tail'], strict=True)
scan(['plain,  ,"quoted",a  b'], skipinitialspace=True)
scan(['"x"\\a,b', '""\\', 'next,row'], escapechar='\\')
scan(['"x"\\a,b'], escapechar='\\', strict=True)
previous = csv.field_size_limit(3)
for text in ['🍒🍒🍒,q', '🍒🍒🍒🍒', '"a""b",c', '"a""bc"', 'a\\,b,c', 'a\\,bc,c']:
    scan([text], escapechar='\\')
csv.field_size_limit(previous)
first = csv.reader([])
print(first.dialect is csv.get_dialect('excel'), first.dialect is csv.reader([]).dialect)
csv.register_dialect('excel', delimiter=';')
print(next(csv.reader(['a,b;c'])), next(csv.reader(['a,b;c'], 'excel')))
csv.unregister_dialect('excel')
print(next(csv.reader(['a,b;c'])))
