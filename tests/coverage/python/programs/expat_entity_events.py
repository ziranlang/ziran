# Covers: stdlib.pyexpat.ParserCreate
# Reads: stdlib.pyexpat.XMLParserType.DefaultHandler stdlib.pyexpat.XMLParserType.DefaultHandlerExpand stdlib.pyexpat.XMLParserType.ExternalEntityRefHandler stdlib.pyexpat.XMLParserType.NotStandaloneHandler stdlib.pyexpat.XMLParserType.SkippedEntityHandler
import pyexpat

for expand in (False, True):
    parser = pyexpat.ParserCreate()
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
    parser = pyexpat.ParserCreate()
    parser.ExternalEntityRefHandler = lambda *args: 0
    try:
        parser.Parse('<!DOCTYPE p [' + declared + ']><p>&x;</p>', True)
    except pyexpat.ExpatError as error:
        print(error.code, str(error))
