# Covers: stdlib.tomllib
from tomllib import loads

text = r'''basic = "abc\t\r\n\f\b\\\"\u00F1\U0001F642"
literal = 'C:\work\test'
message = """
Hello \
   world!
Next line"""
quoted = """a "b" and "" and end""""
array = [
    'a # not a comment', # ignored
    { key = "=", sub = [true, false] },
]
'''
print(loads(text))
print(loads("line = '''\r\nraw \\n\r\ntext'''"))
print(loads(r'"\u0041"."space key" = "q"'))
