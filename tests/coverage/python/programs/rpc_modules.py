# Covers: stdlib.xmlrpc.client.base64 stdlib.xmlrpc.client.errno stdlib.xmlrpc.client.expat stdlib.xmlrpc.client.sys stdlib.xmlrpc.client.time
import xmlrpc.client as rpc
from xmlrpc.client import time, errno, base64, expat, sys
import base64 as codec
import errno as codes
import sys as system
import time as clock
from xml.parsers import expat as parser

print(rpc.base64 is base64 is codec, rpc.errno is errno is codes)
print(rpc.expat is expat is parser, rpc.sys is sys is system, rpc.time is time is clock)
packet = rpc.dumps((rpc.Binary(b'\xff\x00abc'),), methodname='echo')
chunks = []
reader = rpc.expat.ParserCreate()
reader.CharacterDataHandler = chunks.append
reader.Parse(packet, True)
print(rpc.base64.b64decode(''.join(chunks).split('echo')[-1].strip()))
print(rpc.time.strftime('%Y%m%dT%H:%M:%S', rpc.time.gmtime(946684800)))
print(rpc.errno.errorcode[rpc.errno.ECONNRESET], rpc.errno.errorcode[rpc.errno.EPIPE])
print(rpc.sys.getdefaultencoding(), packet.encode(rpc.sys.getdefaultencoding()).startswith(b'<?xml'))
