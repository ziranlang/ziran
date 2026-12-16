import requests


class Raw:
    def __init__(self, close_error=False, release_error=False):
        self.events = []
        self.close_error = close_error
        self.release_error = release_error

    def close(self):
        self.events.append('close')
        if self.close_error:
            raise ValueError('close failed')

    def release_conn(self):
        self.events.append('release')
        if self.release_error:
            raise ValueError('release failed')


class CloseOnly:
    def __init__(self):
        self.events = []

    def close(self):
        self.events.append('close')


class ReleaseOnly:
    def __init__(self):
        self.events = []

    def release_conn(self):
        self.events.append('release')


for consumed in [False, True]:
    for raw in [Raw(), Raw(True), Raw(False, True), CloseOnly(), ReleaseOnly(), None]:
        response = requests.Response()
        response.raw = raw
        response._content_consumed = consumed
        for attempt in [1, 2]:
            try:
                result = response.close()
                print('closed', consumed, attempt, result,
                      response._content_consumed,
                      raw.events if raw is not None else None,
                      response._content is False)
            except Exception as error:
                print('error', consumed, attempt, type(error).__name__, str(error),
                      response._content_consumed,
                      raw.events if raw is not None else None,
                      response._content is False)

for consumed in [False, True]:
    raw = Raw()
    raw.release_conn = None
    response = requests.Response()
    response.raw = raw
    response._content_consumed = consumed
    print('no-release', response.close(), raw.events, response._content_consumed)
