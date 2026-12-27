# Covers: stdlib.urllib.parse.urldefrag stdlib.urllib.parse.urlparse stdlib.urllib.parse.urlsplit stdlib.urllib.parse.urlunparse stdlib.urllib.parse.urlunsplit
# Reads: stdlib.urllib.parse.DefragResult.fragment stdlib.urllib.parse.DefragResult.url stdlib.urllib.parse.DefragResultBytes.fragment stdlib.urllib.parse.DefragResultBytes.url stdlib.urllib.parse.ParseResult.fragment stdlib.urllib.parse.ParseResult.hostname stdlib.urllib.parse.ParseResult.netloc stdlib.urllib.parse.ParseResult.params stdlib.urllib.parse.ParseResult.password stdlib.urllib.parse.ParseResult.path stdlib.urllib.parse.ParseResult.port stdlib.urllib.parse.ParseResult.query stdlib.urllib.parse.ParseResult.scheme stdlib.urllib.parse.ParseResult.username stdlib.urllib.parse.ParseResultBytes.fragment stdlib.urllib.parse.ParseResultBytes.hostname stdlib.urllib.parse.ParseResultBytes.netloc stdlib.urllib.parse.ParseResultBytes.params stdlib.urllib.parse.ParseResultBytes.password stdlib.urllib.parse.ParseResultBytes.path stdlib.urllib.parse.ParseResultBytes.port stdlib.urllib.parse.ParseResultBytes.query stdlib.urllib.parse.ParseResultBytes.scheme stdlib.urllib.parse.ParseResultBytes.username stdlib.urllib.parse.SplitResult.fragment stdlib.urllib.parse.SplitResult.hostname stdlib.urllib.parse.SplitResult.netloc stdlib.urllib.parse.SplitResult.password stdlib.urllib.parse.SplitResult.path stdlib.urllib.parse.SplitResult.port stdlib.urllib.parse.SplitResult.query stdlib.urllib.parse.SplitResult.scheme stdlib.urllib.parse.SplitResult.username stdlib.urllib.parse.SplitResultBytes.fragment stdlib.urllib.parse.SplitResultBytes.hostname stdlib.urllib.parse.SplitResultBytes.netloc stdlib.urllib.parse.SplitResultBytes.password stdlib.urllib.parse.SplitResultBytes.path stdlib.urllib.parse.SplitResultBytes.port stdlib.urllib.parse.SplitResultBytes.query stdlib.urllib.parse.SplitResultBytes.scheme stdlib.urllib.parse.SplitResultBytes.username
import urllib.parse as url

text = 'https://user:pw@Example.ORG:8443/folder/file;v=3?x=1#anchor'
for data in (text, text.encode()):
    parsed = url.urlparse(data)
    split = url.urlsplit(data)
    defrag = url.urldefrag(data)
    print(parsed.scheme, parsed.netloc, parsed.path, parsed.params, parsed.query, parsed.fragment)
    print(parsed.username, parsed.password, parsed.hostname, parsed.port)
    print(split.scheme, split.netloc, split.path, split.query, split.fragment)
    print(split.username, split.password, split.hostname, split.port)
    print(defrag.url, defrag.fragment)
    print(url.urlunparse(parsed), url.urlunsplit(split))
for host in ('[::1]:9000', 'u:@Example.test', 'test:70000', 'test:bad'):
    parts = url.urlsplit('https://' + host)
    try:
        print(parts.hostname, parts.username, parts.password, parts.port)
    except ValueError as exc:
        print(str(exc))
for address in (b'//x:abc', b'//x:70000x', b'//x:65536', b'//x:00080', '//x:９', "//x:a'b", '//x:a"b', '//x:a\\b'):
    value = url.urlsplit(address)
    try:
        print(value.port)
    except ValueError as exc:
        print(str(exc))
for raw in ('9' * 80 + 'x', '9' * 80, 'a\n\r\tb', 'a\x01\x7f\u200b', '🧭'):
    value = url.SplitResult('https', 'host:' + raw, '', '', '')
    try:
        print(value.port)
    except ValueError as exc:
        print(str(exc))
