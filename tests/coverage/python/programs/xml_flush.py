# Covers: stdlib.xml
# Calls: stdlib.xml.etree.ElementTree.XMLParser.flush stdlib.xml.etree.ElementTree.XMLPullParser.flush
import xml.etree.ElementTree as ET


class Target:
    def start(self, name, attrs):
        print('start', name, attrs)

    def end(self, name):
        print('end', name)


parser = ET.XMLParser(target=Target())
pull = ET.XMLPullParser(events=('start', 'end'))
for part in ['<container', '>', '<child key="12"', '/>', '</container', '>']:
    parser.feed(part)
    pull.feed(part)
    print('fed', part, [(kind, e.tag) for kind, e in pull.read_events()])
    print('flush', parser.flush(), pull.flush(), [(kind, e.tag) for kind, e in pull.read_events()])
print(parser.close(), pull.close())
for p in (parser, pull):
    try:
        p.flush()
    except (ValueError, ET.ParseError) as error:
        print(type(error).__name__, str(error))
