# Covers: stdlib.xml
from xml.etree.ElementTree import XML, ParseError

for s in ['<r>&#x0;</r>', '<r>&#x110000;</r>', '<r a="<"/>', '<r xmlns:p=""><p:x/></r>', '<r xmlns:xml="wrong"/>', '<r xmlns:xmlns="uri"/>', '<r xmlns:n="http://www.w3.org/XML/1998/namespace"/>', '<r xmlns:b="u" xmlns:a="u" a:x="1" b:x="2"/>', '<r>\n<x>é</r>', '<r a=unquoted/>', '<r>abc]]></r>', '<r><!--oops</r>', '<a>\r\nb\rc</z>', '<r>&oops</r>', '<r>&;</r>']:
    try:
        XML(s)
        print('accepted')
    except ParseError as e:
        print(e.code, e.position, str(e))
