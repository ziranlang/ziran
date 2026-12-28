from xmlrpc import client
print(client.http.HTTPStatus.ACCEPTED.phrase)
print(client.urllib.parse.urlparse('https://example.org?x=2').query)
