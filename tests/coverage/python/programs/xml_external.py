# Covers: stdlib.xml.parsers.expat.XML_PARAM_ENTITY_PARSING_NEVER stdlib.xml.parsers.expat.XML_PARAM_ENTITY_PARSING_ALWAYS stdlib.xml.parsers.expat.XML_PARAM_ENTITY_PARSING_UNLESS_STANDALONE
# Calls: stdlib.xml.parsers.expat.XMLParserType.UseForeignDTD stdlib.xml.parsers.expat.XMLParserType.SetParamEntityParsing stdlib.xml.parsers.expat.XMLParserType.ExternalEntityParserCreate
from xml.parsers import expat

for mode in (expat.XML_PARAM_ENTITY_PARSING_NEVER,
             expat.XML_PARAM_ENTITY_PARSING_UNLESS_STANDALONE,
             expat.XML_PARAM_ENTITY_PARSING_ALWAYS):
    for kind in ('foreign', 'external', 'standalone'):
        parser = expat.ParserCreate()
        parser.SetBase('memory')
        print(mode, kind, parser.SetParamEntityParsing(mode), parser.UseForeignDTD(kind == 'foreign'))
        parser.StartElementHandler = lambda name, attrs: print('open', name, attrs)
        parser.CharacterDataHandler = lambda text: print('data', text)

        def external(context, base, system, public):
            print('external', context, base, system, public)
            child = parser.ExternalEntityParserCreate(context)
            print(type(child) is expat.XMLParserType, child.GetBase(), child.intern is parser.intern)
            if context is None:
                return child.Parse('<!ATTLIST root color CDATA "blue">', True)
            return child.Parse('before<part/>after', True)

        parser.ExternalEntityRefHandler = external
        prefix = '<?xml version="1.0" standalone="yes"?>' if kind == 'standalone' else ''
        if kind != 'foreign':
            prefix += '<!DOCTYPE root SYSTEM "doc.dtd" [<!ENTITY more SYSTEM "more.xml">]>'
        print(parser.Parse(prefix + ('<root/>' if kind == 'foreign' else '<root>&more;</root>'), True))
        print(parser.SetParamEntityParsing(mode))
        try:
            parser.UseForeignDTD()
        except expat.ExpatError as error:
            print(error.code, str(error))

for chunk in ('', '<', '<x>', '<x/>'):
    parser = expat.ParserCreate()
    parser.Parse(chunk, False)
    print(chunk, parser.SetParamEntityParsing(expat.XML_PARAM_ENTITY_PARSING_ALWAYS))
    try:
        parser.UseForeignDTD()
    except expat.ExpatError as error:
        print(error.code, str(error))
