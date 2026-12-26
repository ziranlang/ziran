# Covers: stdlib.pprint
# Calls: stdlib.pprint.PrettyPrinter stdlib.pprint.PrettyPrinter.format stdlib.pprint.PrettyPrinter.isreadable stdlib.pprint.PrettyPrinter.isrecursive stdlib.pprint.PrettyPrinter.pprint stdlib.pprint.pformat stdlib.pprint.pp stdlib.pprint.pprint
from pprint import PrettyPrinter, pprint, pp, pformat
from io import StringIO

buffer = StringIO()
printer = PrettyPrinter(stream=buffer, indent=2, width=12)
obj = {'second': 2, 'first': [1, 2], 'third': None}
print(printer.pprint(obj), repr(buffer.getvalue()))
print(pp(obj, stream=buffer), pprint(obj, stream=buffer))
print(repr(buffer.getvalue()))
print(printer.isrecursive(obj), printer.isreadable(obj))
print(printer.format(obj, {}, 1, 0))
print(pformat([123456789, -12345, True], underscore_numbers=True))
