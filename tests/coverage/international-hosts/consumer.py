import urllib.parse as url

assert url.idna_ascii('Bücher。Faß.de') == 'xn--bcher-kva.xn--fa-hia.de'
assert url.idna_unicode('xn--bcher-kva.example') == 'bücher.example'
assert url.uri_resolve('http://a/b/c/d;p?q', '../g') == 'http://a/b/g'
assert url.uri_valid('urn:example:a')
assert not url.uri_valid('http://[:::1]')
assert url.url_valid('https://例え.テスト:443/')
assert not url.url_valid('http://bad..host')
assert url.urljoin('http://a/b/c/d;p?q', 'http:g') == 'http://a/b/c/g'
print('urllib.parse international hosts passed')
