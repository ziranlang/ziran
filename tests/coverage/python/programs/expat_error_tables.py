# Covers: stdlib.pyexpat.errors stdlib.xml.parsers.expat.errors
import pyexpat
from xml.parsers import expat

print(pyexpat.errors is expat.errors, pyexpat.errors.__name__)
for code, message in sorted(pyexpat.errors.messages.items()):
    print(code, message, expat.errors.codes[message] == code, pyexpat.ErrorString(code) == message)
print(expat.ErrorString(0), pyexpat.ErrorString(1000))
for text, expected in [('<a>', expat.errors.XML_ERROR_NO_ELEMENTS),
                       ('<a></x>', expat.errors.XML_ERROR_TAG_MISMATCH),
                       ('<a>&missing;</a>', expat.errors.XML_ERROR_UNDEFINED_ENTITY),
                       ('<a b="x" b="y"/>', expat.errors.XML_ERROR_DUPLICATE_ATTRIBUTE)]:
    try:
        expat.ParserCreate().Parse(text, True)
    except expat.ExpatError as error:
        print(error.code, expat.errors.codes[expected] == error.code, expected == pyexpat.ErrorString(error.code))
