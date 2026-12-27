# Covers: stdlib.urllib.parse.parse_qsl stdlib.urllib.parse.quote_from_bytes stdlib.urllib.parse.quote_plus stdlib.urllib.parse.unquote stdlib.urllib.parse.unquote_plus stdlib.urllib.parse.unquote_to_bytes stdlib.urllib.parse.urlencode stdlib.urllib.parse.urljoin
import urllib.parse as url

pairs = [('city', 'A B'), ('city', 'München'), ('blank', ''), ('key', '+/=&')]
query = url.urlencode(pairs)
print(query, url.parse_qsl(query, keep_blank_values=True))
print(url.urlencode({'x': [1, 2], 'y': 'a b'}, doseq=True))
print(url.quote_plus('é + /'), url.unquote_plus('C%2B%2B+file%2Fpath'))
print(url.unquote('a%2Fb%20c%ZZ'), url.unquote_to_bytes('%ff%00%20raw'))
print(url.quote_from_bytes(b'\x00\xff/a+b', safe=''))
for relative in ('../c', '/root', '?x=1', '#part', '//other.test/a'):
    print(url.urljoin('https://example.org/a/b?x=0', relative))
