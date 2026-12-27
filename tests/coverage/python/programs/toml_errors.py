# Covers: stdlib.tomllib stdlib.tomllib.TOMLDecodeError
from tomllib import loads, TOMLDecodeError

for text in ['=', 'k', 'k =', 'k=01', 'a=[1,2', 'a={k=1,}', 'x=1\nx=2', '[a]\n[a]', '[table', '[[new]',
             'x={a=1,a=2}', 'x={a={b=1},a.b=2}', 'a={}\n[[a.b]]', 'x={a=1}\nx.b=2', 'a.b=1\n[a]', 'a=1\n[a.b]', 'a=2023-02-29', 'a=2024-13-01',
             'x="abc', 'x="\\q"', 'x="\\uD800"', 'x="\\U00zh"', 'x="ok" trailing', 'x=true\n\n?']:
    try:
        print(loads(text))
    except TOMLDecodeError as e:
        print(str(e))
