# Covers: stdlib.sre_compile
import warnings

with warnings.catch_warnings():
    warnings.simplefilter('ignore', DeprecationWarning)
    import sre_compile as compiler
    import sre_parse as parser

for pattern in ('ababaca', r'a|[b-d]', r'^a(\d+?)b$', r'(?i)[ips]+', r'(?:xy){2,4}',
                r'(?<=xy)(?!zz).', r'(?P<word>\w+)-(?P=word)', r'(?>a|ab)++',
                r'[a-zA-Z0-9_]', r'[ÀЁΣx0-9]', r'(?i)ΣKᾀ',
                r'(a)?(?(1)b|c)', r'(?s:.)[\s\S]', b'ab+'):
    parsed = parser.parse(pattern)
    print(pattern, [int(word) for word in compiler._code(parsed, 0)])
print(compiler._generate_overlap_table('aabaabaa'))
compiler.dis(compiler._code(parser.parse('ab+'), 0))
pattern = compiler.compile(r'(?P<key>[a-z]+)=([0-9]+)')
print(pattern.findall('x=1 and xyz=234'))
print(pattern.search('abc=45').group('key'))
folded = compiler.compile('Abc', compiler.SRE_FLAG_IGNORECASE)
print(folded.flags, folded.findall('abc ABC Abc'))
try:
    compiler.compile('(?<=a+)b')
except compiler.PatternError as exc:
    print(exc.msg)
