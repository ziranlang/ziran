# Covers: stdlib.xml.parsers
# Calls: stdlib.xml.parsers.expat.ErrorString
import xml.parsers
from xml.parsers import expat

print(xml.parsers.expat is expat)
for code in (2, 3, 4, 7, 8, 9, 11, 9999):
    print(code, expat.ErrorString(code))
