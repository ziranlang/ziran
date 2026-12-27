# Covers: stdlib.pyexpat.XML_PARAM_ENTITY_PARSING_NEVER stdlib.pyexpat.XML_PARAM_ENTITY_PARSING_ALWAYS stdlib.pyexpat.XML_PARAM_ENTITY_PARSING_UNLESS_STANDALONE
# Calls: stdlib.pyexpat.XMLParserType.UseForeignDTD stdlib.pyexpat.XMLParserType.SetParamEntityParsing stdlib.pyexpat.XMLParserType.ExternalEntityParserCreate
import pyexpat

for mode in (pyexpat.XML_PARAM_ENTITY_PARSING_NEVER,
             pyexpat.XML_PARAM_ENTITY_PARSING_UNLESS_STANDALONE,
             pyexpat.XML_PARAM_ENTITY_PARSING_ALWAYS):
    for kind in ('foreign', 'external', 'standalone'):
        parser = pyexpat.ParserCreate()
        parser.SetBase('memory')
        print(mode, kind, parser.SetParamEntityParsing(mode), parser.UseForeignDTD(kind == 'foreign'))
        parser.StartElementHandler = lambda name, attrs: print('open', name, attrs)
        parser.CharacterDataHandler = lambda text: print('data', text)

        def external(context, base, system, public):
            print('external', context, base, system, public)
            child = parser.ExternalEntityParserCreate(context)
            print(type(child) is pyexpat.XMLParserType, child.GetBase(), child.intern is parser.intern)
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
        except pyexpat.ExpatError as error:
            print(error.code, str(error))
