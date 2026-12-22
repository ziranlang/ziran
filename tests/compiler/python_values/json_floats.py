import json

# Python passes its own float objects to these packages. Each case is compared with
# CPython; known.txt names those that still differ.
x = 1.5
w = 2.0


def show(name, value):
    try:
        text = repr(value())
    except Exception as error:
        text = type(error).__name__ + ": " + str(error)
    print(name, "=>", text)


show('json.dumps(x)', lambda: json.dumps(x))
show('json.dumps(w)', lambda: json.dumps(w))
show("json.dumps([x,w,{'a':w}])", lambda: json.dumps([x,w,{'a':w}]))
show('json.dumps({w:1,x:2})', lambda: json.dumps({w:1,x:2}))
show("json.loads('2.0')", lambda: json.loads('2.0'))
show("json.loads('[1.5,2.0,2]')", lambda: json.loads('[1.5,2.0,2]'))
show('json.loads(\'{"a":2.0}\')', lambda: json.loads('{"a":2.0}'))
show("type(json.loads('2.0')).__name__", lambda: type(json.loads('2.0')).__name__)
show("type(json.loads('2')).__name__", lambda: type(json.loads('2')).__name__)
show('json.dumps(1e16)', lambda: json.dumps(1e16))
show('json.dumps(-0.0)', lambda: json.dumps(-0.0))
show("json.loads('1e2')", lambda: json.loads('1e2'))
show('json.dumps([w],indent=1)', lambda: json.dumps([w],indent=1))
show('json.dumps(1e100)', lambda: json.dumps(1e100))
show("json.loads('-0.0')", lambda: json.loads('-0.0'))
