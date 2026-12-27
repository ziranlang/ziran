# Covers: stdlib.re.compile
# Reads: stdlib.re.Match.endpos stdlib.re.Match.lastgroup stdlib.re.Match.lastindex stdlib.re.Match.pos stdlib.re.Match.re stdlib.re.Match.regs stdlib.re.Match.string stdlib.re.Pattern.flags stdlib.re.Pattern.groupindex stdlib.re.Pattern.groups stdlib.re.Pattern.pattern stdlib.re.PatternError.args
import re

pattern = re.compile(r'(?P<key>[a-z]+)=(?P<count>[0-9]+)')
print(pattern.pattern, pattern.flags, pattern.groups, sorted(pattern.groupindex.items()))
match = pattern.search('**part=403; other=5', 1, 11)
print(match.pos, match.endpos, match.string, match.regs, match.lastindex, match.lastgroup)
print(match.re is pattern, match.re.pattern)
error = re.PatternError('broken', 'a\nbc', 3)
print(error.args, error.msg, error.pattern, error.pos, error.lineno, error.colno)
