import requests


class Reader:
    def __init__(self, chunks):
        self.chunks = chunks
        self.reads = []

    def read(self, size):
        self.reads.append(size)
        return self.chunks.pop(0) if self.chunks else b''


for chunks in [[b'ab', b'cd', b''], [b'', b'unread'],
               [bytes([0, 128, 255]), b'x', b'']]:
    response = requests.Response()
    response.status_code = 200
    response.raw = Reader(chunks)
    print('before', response.raw.reads, response._content_consumed)
    content = response.content
    print('content', list(content), response.raw.reads, response._content_consumed)
    print('cached', response.content is content, list(response.content),
          response.raw.reads)
    print('reused', [list(chunk) for chunk in response.iter_content(2)])

response = requests.Response()
response.status_code = 200
response.raw = Reader([b'ab', b'cd', b'ef', b''])
cursor = response.iter_content(2)
print('partial', list(next(cursor)), response.raw.reads, response._content_consumed)
print('remaining', list(response.content), response.raw.reads,
      response._content_consumed)
print('old-cursor', list(cursor), response.raw.reads)

response = requests.Response()
response.status_code = 200
response.raw = Reader([b'a', b''])
print('consumed', [list(chunk) for chunk in response.iter_content(1)])
try:
    response.content
except Exception as error:
    print(type(error).__name__, str(error))

for status, raw in [(0, Reader([b'unread'])), (200, None)]:
    response = requests.Response()
    response.status_code = status
    response.raw = raw
    print('absent', response.content, response._content_consumed)
