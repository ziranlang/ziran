# Covers: stdlib.xmlrpc.client.Boolean stdlib.xmlrpc.client.ExpatParser stdlib.xmlrpc.client.Unmarshaller stdlib.xmlrpc.client.boolean stdlib.xmlrpc.client.escape
# Calls: stdlib.xmlrpc.client.Unmarshaller.data stdlib.xmlrpc.client.Unmarshaller.end stdlib.xmlrpc.client.Unmarshaller.start stdlib.xmlrpc.client.Unmarshaller.xml
import xmlrpc.client as rpc

text = rpc.escape('x < y & z > x')
print(text, rpc.Boolean(0), rpc.boolean([3]))
target = rpc.Unmarshaller(use_builtin_types=True)
parser = rpc.ExpatParser(target)
xml = rpc.dumps((text, rpc.Boolean(1)), methodname='validate')
parser.feed(xml[:45])
parser.feed(xml[45:])
print(parser.close(), target.close(), target.getmethodname())
target = rpc.Unmarshaller()
target.xml(None, None)
for tag in ('params', 'param', 'value', 'string'):
    target.start(tag, {})
target.data('first')
target.data(' second')
for tag in ('string', 'value', 'param', 'params'):
    target.end(tag)
print(target.close(), target.getmethodname())
