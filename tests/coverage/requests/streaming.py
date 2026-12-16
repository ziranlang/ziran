import requests


for label, size in [('none', None), ('zero', 0), ('negative', -2),
                    ('true', True), ('false', False), ('one', 1),
                    ('three', 3), ('large', 20), ('float', 1.0), ('text', '2')]:
    response = requests.Response()
    response._content = b'abcdef'
    response._content_consumed = True
    try:
        chunks = response.iter_content(size)
        print('created', label, response._content_consumed)
        print([list(chunk) for chunk in chunks])
    except Exception as error:
        print('error', label, type(error).__name__, str(error))

for size in [1, 2, 3, 4]:
    response = requests.Response()
    response._content = b'a\xe2\x82\xac\xf0\x9f\x92\xa9\xff\xe2'
    response._content_consumed = True
    response.encoding = 'utf-8'
    chunks = response.iter_content(size, True)
    print(size, list(chunks))


class Reader:
    def __init__(self):
        self.reads = []
        self.chunks = [b'ab', b'cd', b'']

    def read(self, size):
        self.reads.append(size)
        return self.chunks.pop(0)


response = requests.Response()
response.status_code = 200
response.raw = Reader()
chunks = response.iter_content(2)
print('lazy', response.raw.reads, response._content_consumed)
print(list(next(chunks)), response.raw.reads, response._content_consumed)
print([list(chunk) for chunk in chunks], response.raw.reads, response._content_consumed)
try:
    response.iter_content(2)
except Exception as error:
    print(type(error).__name__, str(error))
