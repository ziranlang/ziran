# Covers: stdlib.re.compile stdlib.re.finditer stdlib.re.sub
import re


pattern = re.compile(r'(?P<key>[a-z]+)=(?P<value>[^;]+)(;)?')
text = '😀a=é;🌐bc=😀🎀;z=末'
for item in pattern.finditer(text):
    print(item.pos, item.endpos, item.span(), item.regs)
    print(item.group(), item.group(1, 'value', 3), item.groups('-'), sorted(item.groupdict().items()))
    print(item.expand(r'\2:\1'))
print(pattern.findall(text, 2, 13))
print([(m.group(), m.pos, m.endpos) for m in pattern.finditer(text, 2, 13)])
print(re.sub(r'=([0-9A-F]{2})', lambda m: chr(int(m.group(1), 16)), '😁=3F😀=21'))
print([m.span() for m in re.finditer('', 'Añ☀😀')])
print(re.compile('').split('äñ😀'))
