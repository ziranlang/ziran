# Covers: stdlib.configparser.ParsingError stdlib.configparser.MissingSectionHeaderError stdlib.configparser.MultilineContinuationError
# Calls: stdlib.configparser.MissingSectionHeaderError.append stdlib.configparser.MissingSectionHeaderError.combine stdlib.configparser.MultilineContinuationError.append stdlib.configparser.MultilineContinuationError.combine stdlib.configparser.ParsingError.append stdlib.configparser.ParsingError.combine
import configparser as c

first = c.ParsingError('first.ini', 3, 'line A\n')
print(first.args, first.errors, str(first))
second = c.ParsingError('second.ini')
print(second.append(12, 'line B'), second.append(105, 'line C\t'))
print(first.combine([second]) is first, first.errors, str(first))
for cls in (c.MissingSectionHeaderError, c.MultilineContinuationError):
    error = cls('input.ini', 1, 'key')
    print(error.combine([]) is error)
    try:
        error.append(4, 'broken')
    except AttributeError as exc:
        print(str(exc))
    error.errors = []
    print(error.combine([first]) is error, error.errors, str(error))
try:
    c.ConfigParser().read_string('[x]\nbroken\nmore\n', source='test.ini')
except c.ParsingError as error:
    print(error.errors, error.append(4, 'last'), str(error))
