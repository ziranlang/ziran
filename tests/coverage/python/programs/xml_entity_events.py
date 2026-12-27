# Covers: stdlib.xml.parsers.expat.ParserCreate
# Reads: stdlib.xml.parsers.expat.XMLParserType.DefaultHandler stdlib.xml.parsers.expat.XMLParserType.DefaultHandlerExpand stdlib.xml.parsers.expat.XMLParserType.ExternalEntityRefHandler stdlib.xml.parsers.expat.XMLParserType.NotStandaloneHandler stdlib.xml.parsers.expat.XMLParserType.SkippedEntityHandler
from xml.parsers import expat

for expand in (False, True):
    parser = expat.ParserCreate()
    events = []
    if expand:
        parser.DefaultHandlerExpand = events.append
        print(callable(parser.DefaultHandlerExpand))
    else:
        parser.DefaultHandler = events.append
        print(callable(parser.DefaultHandler))
    parser.SkippedEntityHandler = lambda name, parameter: events.append(('skip', name, parameter))
    parser.NotStandaloneHandler = lambda: events.append('not standalone') or 1
    parser.ExternalEntityRefHandler = lambda *args: events.append(('external', args)) or 1
    parser.CharacterDataHandler = lambda text: events.append(('data', text))
    print(callable(parser.SkippedEntityHandler), callable(parser.NotStandaloneHandler),
          callable(parser.ExternalEntityRefHandler))
    parser.Parse('<!DOCTYPE p SYSTEM "more.dtd" [<!ENTITY local "a&amp;b"><!ENTITY e SYSTEM "e.txt">]>', False)
    parser.Parse('<p>x&local;&other;&e;<!--note--><?run a?><i/>y</p>', True)
    print(events)
for declared in ('<!ENTITY x "&x;">', '<!ENTITY x SYSTEM "input">'):
    parser = expat.ParserCreate()
    parser.ExternalEntityRefHandler = lambda *args: 0
    try:
        parser.Parse('<!DOCTYPE p [' + declared + ']><p>&x;</p>', True)
    except expat.ExpatError as error:
        print(error.code, str(error))

for doc in ('<!DOCTYPE r SYSTEM "id"><r/>',
            '<!DOCTYPE r [<!ENTITY x SYSTEM "id">]><r a="&x;"/>',
            '<!DOCTYPE r [<!NOTATION n SYSTEM "fmt"><!ENTITY x SYSTEM "id" NDATA n>]><r>&x;</r>',
            '<!DOCTYPE r [<!ENTITY a "&b;"><!ENTITY b "&a;">]><r>&a;</r>'):
    parser = expat.ParserCreate()
    parser.NotStandaloneHandler = lambda: 0
    try:
        parser.Parse(doc, True)
    except expat.ExpatError as error:
        print(error.code, str(error))
