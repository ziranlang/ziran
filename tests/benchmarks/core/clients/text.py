import urllib.parse

for i in range(16):
    print(urllib.parse.urljoin('https://example.org/a/b/c', '../p/' + str(i) + '?q=a#b'))
