# Covers: stdlib.json.JSONDecoder
# Calls: stdlib.json.JSONDecoder.decode stdlib.json.JSONDecoder.raw_decode
import json

calls = []


def number(text):
    calls.append(text)
    return 'number ' + text


decoder = json.JSONDecoder(parse_int=number, parse_float=number, parse_constant=str,
                           object_pairs_hook=lambda items: items)
print(decoder.decode(' \n {"x": 3, "x": 4.5, "y":[NaN, Infinity, -Infinity]} \t'))
print(calls)
for doc, pos in (('a [1, 2]  false', 2), ('☀😀"é😀" trailing', 2), ('truefalse', 0),
                 ('0123', 0), ('3.0e+02x', 0), ('  true', 0), ('1e', 0), ('-Infinity!', 0),
                 ('\nxx[1,]', 3), ('{}', 4), ('xx"abc', 2), ('{}', -1)):
    try:
        print(decoder.raw_decode(doc, idx=pos))
    except json.JSONDecodeError as error:
        print(error.msg, error.pos, error.lineno, error.colno, error.doc == doc)
    except ValueError as error:
        print(str(error))
print(calls)
loose = json.JSONDecoder(strict=False, object_hook=lambda item: item['name'])
print(loose.raw_decode('{"name":"a\nb"}{}'))
try:
    decoder.decode(' [1] extra')
except json.JSONDecodeError as error:
    print(str(error))
for doc in ('"line\n', '[NaN,]', '{"k":Infinity,}', '[-Infinity "bad"]', '["a\tb",]'):
    try:
        loose.raw_decode(doc)
    except json.JSONDecodeError as error:
        print(error.msg, error.pos, error.lineno, error.colno, error.doc == doc)
