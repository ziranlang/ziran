# Covers: stdlib.xml stdlib._elementtree stdlib.pyexpat stdlib.xml.etree
import xml.etree.ElementTree
from xml.etree import ElementTree as ET
from xml.etree.ElementTree import *
import xml.parsers.expat as expat
import _elementtree, pyexpat
print(xml.__name__,xml.etree.__name__,ET.__name__,_elementtree.__name__)
print(expat.__name__,pyexpat.__name__,expat is pyexpat,expat.ParserCreate is pyexpat.ParserCreate)
print(Element is _elementtree.Element,ParseError is _elementtree.ParseError)
print(ET is xml.etree.ElementTree,XML is fromstring,VERSION)
print(tostring(XML('<root attr="1"/>')))
