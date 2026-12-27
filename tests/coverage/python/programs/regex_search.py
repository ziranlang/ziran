# Covers: stdlib.re.Match stdlib.re.Pattern stdlib.re.compile stdlib.re.escape stdlib.re.finditer stdlib.re.fullmatch stdlib.re.match stdlib.re.purge stdlib.re.search stdlib.re.split stdlib.re.sub stdlib.re.subn
# Calls: stdlib.re.Match.end stdlib.re.Match.expand stdlib.re.Match.group stdlib.re.Match.groupdict stdlib.re.Match.groups stdlib.re.Match.span stdlib.re.Match.start stdlib.re.Pattern.findall stdlib.re.Pattern.finditer stdlib.re.Pattern.fullmatch stdlib.re.Pattern.match stdlib.re.Pattern.scanner stdlib.re.Pattern.search stdlib.re.Pattern.split stdlib.re.Pattern.sub stdlib.re.Pattern.subn
import re

pattern = re.compile(r'(?P<key>[a-z]+)=(\d+)')
text = 'x=73; y=10'
print(isinstance(pattern, re.Pattern), isinstance(pattern.match(text), re.Match))
first = pattern.match(text)
last = pattern.fullmatch('z=0')
print(first.groups(), last.groupdict())
match = pattern.search(text, 4)
print(match.group(0), match.group('key'), match.start(1), match.end(2), match.span())
print(match.expand(r'\2:\1'), pattern.findall(text))
print([item.group(0) for item in pattern.finditer(text)])
print(pattern.split(text), pattern.sub(r'\1', text), pattern.subn('#', text, count=1))
scanner = pattern.scanner(text)
print(scanner.match().group(2), scanner.search().group(2), scanner.search())
print(re.match('x', text).span(), re.search('y', text).span(), re.fullmatch('x', text))
print(re.sub('x', 'z', text), re.subn('=', ':', text), re.split(r';\s+', text))
print([item.group() for item in re.finditer(r'\d+', text)])
print(re.escape('a+b [x]'))
print(re.compile(pattern.pattern) is pattern, re.purge(), re.compile(pattern.pattern) is pattern)
