# Covers: stdlib.csv.Error stdlib.csv.Sniffer stdlib.csv.Sniffer.has_header stdlib.csv.Sniffer.sniff
import csv

sniffer = csv.Sniffer()
for sample in ('name,score\nAlice,2\nBob,4\n', '1;2;3\n4;5;6\n7;8;9\n',
               'fruit|price\napple|3\nmelon|2\n', '"a"\t"b"\n"x"\t"y"\n',
               'id, value\n1, "hello, world"\n2, "say ""hi"""\n'):
    d = csv.Sniffer.sniff(sniffer, sample)
    print(repr(d.delimiter), d.quotechar, d.skipinitialspace, d.doublequote, csv.Sniffer.has_header(sniffer, sample))
    print(list(csv.reader(sample.splitlines(), d)))
try:
    sniffer.sniff('a,b\n1,2', delimiters='|;')
except csv.Error as error:
    print(str(error))
