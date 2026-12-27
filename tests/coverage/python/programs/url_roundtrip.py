# Covers: stdlib.urllib.parse.DefragResult stdlib.urllib.parse.DefragResultBytes stdlib.urllib.parse.ParseResult stdlib.urllib.parse.ParseResultBytes stdlib.urllib.parse.SplitResult stdlib.urllib.parse.SplitResultBytes
# Calls: stdlib.urllib.parse.DefragResult.count stdlib.urllib.parse.DefragResult.encode stdlib.urllib.parse.DefragResult.geturl stdlib.urllib.parse.DefragResult.index stdlib.urllib.parse.DefragResultBytes.count stdlib.urllib.parse.DefragResultBytes.decode stdlib.urllib.parse.DefragResultBytes.geturl stdlib.urllib.parse.DefragResultBytes.index stdlib.urllib.parse.ParseResult.count stdlib.urllib.parse.ParseResult.encode stdlib.urllib.parse.ParseResult.geturl stdlib.urllib.parse.ParseResult.index stdlib.urllib.parse.ParseResultBytes.count stdlib.urllib.parse.ParseResultBytes.decode stdlib.urllib.parse.ParseResultBytes.geturl stdlib.urllib.parse.ParseResultBytes.index stdlib.urllib.parse.SplitResult.count stdlib.urllib.parse.SplitResult.encode stdlib.urllib.parse.SplitResult.geturl stdlib.urllib.parse.SplitResult.index stdlib.urllib.parse.SplitResultBytes.count stdlib.urllib.parse.SplitResultBytes.decode stdlib.urllib.parse.SplitResultBytes.geturl stdlib.urllib.parse.SplitResultBytes.index
import urllib.parse as url

for record in (url.ParseResult('https', 'Example.org:9', '/path', '', '', 'part'),
               url.SplitResult('http', 'host', '', '', 'frag'),
               url.DefragResult('/docs', 'anchor')):
    print(record.geturl(), record.index(record[-1]), record.count(''))
    binary = record.encode()
    print(binary.geturl(), binary.index(binary[-1]), binary.count(b''))
    print(binary.decode() == record)
for binary in (url.ParseResultBytes(b'https', b'example.com', b'/', b'p', b'q', b''),
               url.SplitResultBytes(b'http', b'host', b'/p', b'', b''),
               url.DefragResultBytes(b'page', b'top')):
    print(binary.geturl(), binary.decode().geturl())
