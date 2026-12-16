"""Pinned Requests callback values, identities, ordering and decoder policies."""
import json
import requests
import struct


def response(document):
    result = requests.Response()
    result._content = document.encode('utf-8')
    result.encoding = 'utf-8'
    return result


def emit(value):
    print(json.dumps(value))


events = []


def integer(text):
    events.append(['int', text])
    return ['int', text]


def floating(text):
    events.append(['float', text])
    return ['float', text]


def constant(text):
    events.append(['constant', text])
    return ['constant', text]


r = response('[-0,123456789012345678901,1.25E+02,NaN,Infinity,-Infinity]')
saved = r.json
emit(saved(parse_int=integer, parse_float=floating, parse_constant=constant))
emit(events)
values = response('[NaN,Infinity,-Infinity,1e9999,-1e9999,-0,-0.0]').json()
emit([values[0] != values[0], values[1] > 0, values[2] < 0,
      values[3] == float('inf'), values[4] == -float('inf'),
      list(struct.pack('>d', values[5])), list(struct.pack('>d', values[6]))])


def pairs(members):
    events.append(['pairs', members, isinstance(members, list),
                   [isinstance(pair, tuple) for pair in members]])
    return tuple(members)


def forbidden(obj):
    raise ValueError('object_hook must lose to pairs')


events = []
result = response('{"x":1,"x":2,"nested":{"😀":3},"empty":{}}').json(
    object_hook=forbidden, object_pairs_hook=pairs)
emit([result, isinstance(result, tuple), isinstance(result[0], tuple), events])


def dictionary(obj):
    events.append([isinstance(obj, dict), list(obj.keys()),
                   isinstance(obj.get('nested'), dict)])
    obj['hooked'] = True
    return obj


events = []
result = response('{"x":1,"x":2,"nested":{"n":3}}').json(object_hook=dictionary)
emit([result, events])
emit(response('{"$type":"payload","constructor":"value","__len__":7}').json())


class Box:
    def __init__(self, value):
        self.value = value


result = response('{"nested":{}}').json(object_hook=lambda obj: Box(obj))
emit([isinstance(result, Box), isinstance(result.value, dict),
      isinstance(result.value['nested'], Box)])

tokens = [{1: 'numeric key'}, (1, 2), [3], {4}, b'bytes', bytearray(b'array'),
          Box('instance'), range(2), iter([5])]
for token in tokens:
    result = response('[1,2]').json(parse_int=lambda text: token)
    emit([type(token).__name__, result[0] is token, result[1] is token,
          result[0] is result[1]])
cycle = []
cycle.append(cycle)
result = response('[1,2]').json(parse_int=lambda text: cycle)
emit([result[0] is cycle, result[0][0] is cycle, result[1] is result[0]])
token = {'kept': [1]}
result = response('{}').json(object_hook=lambda obj: token)
emit([result is token, result['kept'] is token['kept']])

for document in ['1.', '1e+', '[1,]', '{"a":1,}', '{"a":{}}x', '[{},bad]']:
    events = []
    try:
        response(document).json(parse_int=integer, object_pairs_hook=pairs)
        emit('unexpected success')
    except requests.JSONDecodeError as error:
        emit([events, error.msg, error.pos])

for strict in [False, None, 0, True]:
    try:
        emit(response('"line\nfeed\x00"').json(strict=strict))
    except requests.JSONDecodeError as error:
        emit([error.msg, error.pos])

for document, options in [
    ('1', {'bad': True}), ('bad', {'bad': True}),
    ('bad', {'object_hook': 0}), ('{}', {'object_hook': 0}),
    ('{}', {'object_pairs_hook': False}), ('1', {'parse_int': 0}),
    ('1.5', {'parse_float': False}), ('NaN', {'parse_constant': 0}),
    ('1', {'parse_int': 'bad'}), ('1', {'cls': 0}), ('1', {'cls': False})
]:
    try:
        result = response(document).json(**options)
        emit(['value', 'NaN' if result != result else result])
    except Exception as error:
        emit([type(error).__name__, str(error)])


def fail(text):
    raise ValueError('callback failed')


try:
    response('1.').json(parse_int=fail)
except Exception as error:
    emit([type(error).__name__, str(error)])


class Flag:
    def __init__(self, name, value):
        self.name = name
        self.value = value

    def __bool__(self):
        events.append(self.name)
        return self.value

    def __call__(self, text):
        events.append(['call', self.name, text])
        return [self.name, text]


events = []
emit(response('[1,2.5,NaN,3]').json(
    parse_int=Flag('int', True), parse_float=Flag('float', True),
    parse_constant=Flag('constant', True), strict=Flag('strict', False)))
emit(events)
events = []
emit(response('[1,2.5,NaN]').json(
    parse_int=Flag('int', False), parse_float=Flag('float', False),
    parse_constant=Flag('constant', False))[:2])
emit(events)
for option in [[], {}, set(), (), [1], {'x': 1}, {1}, (1,), float('nan')]:
    try:
        emit(['strict', response('"a\nb"').json(strict=option)])
    except Exception as error:
        emit(['strict', type(error).__name__, str(error)])


class Length:
    def __init__(self, size):
        self.size = size

    def __len__(self):
        events.append(['len', self.size])
        return self.size


for option in [Length(0), Length(1), Length(-1), Flag('bad-bool', 1)]:
    events = []
    try:
        emit(['custom', response('"a\nb"').json(strict=option), events])
    except Exception as error:
        emit(['custom', type(error).__name__, str(error), events])

for document, options in [
    ('bad', {'parse_int': Flag('int', False), 'strict': Flag('strict', False)}),
    ('\ufeff{}', {'bad': True, 'parse_int': Flag('int', True)}),
    ('\ufeff{}', {'cls': 0}), ('1', {'self': None})
]:
    events = []
    try:
        emit(['precedence', response(document).json(**options), events])
    except Exception as error:
        emit(['precedence', type(error).__name__, str(error), events])


def json_fail(obj):
    raise json.JSONDecodeError('callback JSON error', '😀x', 1)


try:
    response('{}').json(object_hook=json_fail)
except Exception as error:
    emit([isinstance(error, requests.JSONDecodeError), error.msg, error.doc,
          error.pos, error.lineno, error.colno])


class Decoder:
    def __init__(self, **kwargs):
        self.options = kwargs

    def decode(self, document):
        return (document, self.options)


emit(response('not JSON').json(cls=Decoder, arbitrary='retained', strict=False))


class Callable:
    def __call__(self, text):
        return ['called', text]


emit(response('[1,2]').json(parse_int=Callable()))
try:
    response('1').json(1)
except Exception as error:
    emit([type(error).__name__, str(error)])
