# Covers: stdlib.xml
# Calls: stdlib.xml.etree.ElementTree.C14NWriterTarget stdlib.xml.etree.ElementTree.C14NWriterTarget.comment stdlib.xml.etree.ElementTree.C14NWriterTarget.data stdlib.xml.etree.ElementTree.C14NWriterTarget.end stdlib.xml.etree.ElementTree.C14NWriterTarget.pi stdlib.xml.etree.ElementTree.C14NWriterTarget.start stdlib.xml.etree.ElementTree.C14NWriterTarget.start_ns
import xml.etree.ElementTree as ET

chunks = []
target = ET.C14NWriterTarget(chunks.append, with_comments=True, strip_text=True,
                            qname_aware_tags={'entry'}, rewrite_prefixes=True)
print(target.pi('start', ''), target.comment('one < two'))
print(target.start_ns('ns', 'urn:x'), target.start('{urn:x}root', {'b': '2', 'a': '1'}))
print(target.data('  hello'), target.data(' there  '), target.comment('a&b'))
print(target.start('entry', {}), target.data(' ns:'), target.data('name '))
print(target.end('entry'), target.pi('value', 'x>y'), target.end('{urn:x}root'))
print(target.comment('done'), target.pi('end', ''))
print(chunks)
print(''.join(chunks))
for size in (1, 2, 4, 9, 20):
    chunks = []
    target = ET.C14NWriterTarget(chunks.append, strip_text=True, with_comments=True)
    parser = ET.XMLParser(target=target)
    doc = '<doc xmlns:t="t"><t:p y="3" a="2"> hé&amp;α </t:p><!--mid--><t:q/></doc>'.encode()
    for index in range(0, len(doc), size):
        parser.feed(doc[index:index + size])
    print(size, parser.close(), ''.join(chunks))
