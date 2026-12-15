"""Parse supplied external entities in Expat, without a filesystem resolver."""
import json
import sys
from xml.parsers import expat


def observe(item):
    document = item.startswith("<!DOCTYPE")
    kind, text = ("document", item) if document else item.split(":", 1)
    parser = expat.ParserCreate()
    parser.SetParamEntityParsing(expat.XML_PARAM_ENTITY_PARSING_ALWAYS)
    child = parser if document else parser.ExternalEntityParserCreate(None if kind == "dtd" else "")
    root = []
    content = []

    def start(name, attrs):
        if not root:
            root.extend([name, None, content, sorted(attrs.items())])

    child.StartElementHandler = start
    child.CharacterDataHandler = content.append
    try:
        child.Parse(text, True)
    except expat.ExpatError:
        return "reject"
    if document:
        root[2] = "".join(content)
        return "accept " + json.dumps(root, ensure_ascii=False, separators=(",", ":"))
    return "accept " + kind


print(json.dumps([expat.EXPAT_VERSION, [observe(item) for item in json.loads(sys.argv[1])]]))
