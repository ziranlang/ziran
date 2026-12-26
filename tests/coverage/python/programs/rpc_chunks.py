# Covers: stdlib.xmlrpc stdlib.decimal
# Calls: stdlib.xmlrpc.client.ExpatParser.close stdlib.xmlrpc.client.ExpatParser.feed stdlib.xmlrpc.client.Marshaller stdlib.xmlrpc.client.Unmarshaller.close stdlib.xmlrpc.client.Unmarshaller.getmethodname stdlib.xmlrpc.client.getparser
from xmlrpc.client import getparser, loads, Marshaller
from decimal import Decimal

text='<methodCall><methodName>α.β</methodName><params><param><value><array><data><value>bare &amp; 🐚</value><value><ex:i8>-9223372036854775808</ex:i8></value><value><bigdecimal>32.050</bigdecimal></value><value><nil/></value></data></array></value></param></params></methodCall>'
raw=text.encode('utf-8')
for size in [1,7,len(raw)]:
    p,u=getparser(use_builtin_types=True)
    for i in range(0,len(raw),size):
        p.feed(raw[i:i+size])
    print(p.close(),u.getmethodname())
    result=u.close()[0]
    print(result[0],result[1],result[2]==Decimal('32.05'),str(result[2]),result[3])
print(loads('<methodCall><methodName>no.args</methodName></methodCall>'))
print(Marshaller(allow_none=True).dumps((1,None)))
