# Covers: stdlib.json
# Calls: stdlib.json.JSONEncoder stdlib.json.dump stdlib.json.load stdlib.json.loads
import json, io
class P: pass
def t(f):
    try: print(f())
    except Exception as e: print(type(e).__name__, e)
t(lambda: json.dumps({"b":[1,2.0,None,True],"a":{}, "c":[]}, indent=2))
t(lambda: json.dumps({"b":1,"a":2}, sort_keys=True, separators=(",",":")))
t(lambda: json.dumps({1,2}))
t(lambda: json.dumps(P()))
t(lambda: json.dumps({"x":{1}}, default=list))
t(lambda: json.dumps({(1,2):3}))
t(lambda: json.dumps({(1,2):3, "a":1}, skipkeys=True))
t(lambda: json.dumps({None:1, True:2, 1.5:3, 7:4}))
t(lambda: json.dumps((1,(2,3)), indent="\t"))
t(lambda: json.dumps("é\u2028\U0001F600"))
t(lambda: json.dumps("é", ensure_ascii=False))
t(lambda: json.dumps(float("nan")))
t(lambda: json.dumps(float("nan"), allow_nan=False))
t(lambda: json.dumps(12345678901234567890))
t(lambda: json.dumps([1], indent=0))
t(lambda: json.dumps([1], indent=True))
def loop():
    a = []; a.append(a); return json.dumps(a)
t(loop)
f = io.StringIO()
json.dump({"a": 1.0}, f, indent=1); print(f.getvalue())
f.seek(0); print(json.load(f))
t(lambda: json.loads(5))
t(lambda: json.loads("[1", strict=False))
t(lambda: json.loads('"a\nb"', strict=False))
t(lambda: json.loads('[NaN]', parse_constant=lambda c: c))
t(lambda: json.loads('{"a":[1,{"b":2}]}', object_hook=lambda d: sorted(d.items())))
t(lambda: json.loads(bytearray(b'"\xc3\xa9"')))
t(lambda: json.dumps({"b":1, 2:3}, sort_keys=True))
t(lambda: json.JSONEncoder(indent=1).encode([1]))
class E(json.JSONEncoder):
    def default(self, o):
        if isinstance(o, set): return sorted(o)
        return super().default(o)
t(lambda: json.dumps({"s": {2,1}}, cls=E))
t(lambda: json.dumps(P(), cls=E))

for t in ['{"b":1,"1":2}','12345678901234567890','[1.0,-0,-0.0,1E3,1e400,-5]','"a\\u00e9\\ud83d\\ude00\\n\\/"','NaN','[Infinity,-Infinity]','{"a":1,"a":2}','{"__proto__":1}','[1,]','{"a" 1}','"\\x"','01','[1 2]','','  ','{"a":1,}','"ab\ncd"','tru','1.','-','"abc','[1]x','"\\ud83d"','{1:2}','[']:
    try: print(repr(t), repr(json.loads(t)))
    except Exception as e: print(repr(t), type(e).__name__, e)
print(json.loads(b'{"x": 1.0}'), json.loads(' [] '), json.loads('[[[]]]'))
print(json.loads('{"a":{"b":1.5}}', parse_float=str), json.loads('[1,2.0]', parse_int=float))
print(json.loads('{"a":{"b":2}}', object_hook=lambda d: len(d)), json.loads('{"a":1,"b":2}', object_pairs_hook=lambda p: p))
