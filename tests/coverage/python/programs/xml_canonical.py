# Covers: stdlib.xml.etree.ElementTree.canonicalize
import xml.etree.ElementTree as ET
from io import BytesIO, StringIO

xml = '''<?head arg?><!--hello--><root z="&lt;> &quot;&#x9;&#10;&#13;" a="1" xmlns:t="urn:b" xmlns:s="urn:a">
  <t:record s:k="2" t:id="3" flag="s:code">  a&amp;b&lt;&gt;&#13;  </t:record>
  <value> t:tag </value><del>hidden<!--ignored--><nested/></del>
  <scope xml:space="preserve">   x <inner xml:space="default"> y </inner> z   </scope>
  <!--note & here--><?inside ok?>
</root><!--end--><?stop?>'''
for options in ({}, {'with_comments': True}, {'strip_text': True},
                {'exclude_tags': {'del'}, 'exclude_attrs': {'z', '{urn:a}k'}, 'with_comments': True},
                {'rewrite_prefixes': True, 'qname_aware_attrs': {'flag'},
                 'qname_aware_tags': {'value'}, 'strip_text': True}):
    result = ET.canonicalize(xml, **options)
    print(repr(result))
    sink = StringIO()
    print(ET.canonicalize(from_file=BytesIO(xml.encode()), out=sink, **options), sink.getvalue() == result)
for xml in ('<r xmlns="urn:d"><s><x xmlns=""/></s><y/></r>',
            '<a xmlns:p="one"><p:b><p:c xmlns:p="two"/></p:b><p:d/></a>',
            '<x xmlns:a="u" xmlns:b="u"><b:y a:z="1"/><b:p/></x>',
            '<n>α😀<![CDATA[x<y]]>尾</n>', '<a><!-- skip --><?a b&c?></a>'):
    print(ET.canonicalize(xml))
    print(ET.canonicalize(xml, rewrite_prefixes=True))
for data in (None, '<a>q:unknown</a>', '<x></bad>'):
    try:
        ET.canonicalize(data, qname_aware_tags={'a'})
    except (ValueError, ET.ParseError) as error:
        print(type(error).__name__, str(error))
