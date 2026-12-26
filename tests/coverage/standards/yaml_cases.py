"""Freeze safe_load results independently with the pinned PyYAML release."""
import json
from pathlib import Path

DATA = Path(__file__).parent / 'formats/yaml.json'
VERSION = 'PyYAML 6.0.2 safe_load'
REFERENCE = 'https://github.com/yaml/pyyaml/blob/6.0.2/lib/yaml/__init__.py'
CASES = {
    'Documents': {
        'empty-stream': '',
        'comments-only': '# heading\n  # note\n',
        'explicit-boundaries': '---\nname: example\n...\n# end\n',
        'crlf-records': 'a: 1\r\nb: 2\r\n',
        'trailing-comment': 'value: test # note',
        'literal-hash': 'color: red#dark',
        'unicode-text': 'city: 東京\nword: mañana',
    },
    'Scalars': {
        'null-spellings': '[null, Null, NULL, ~]',
        'boolean-case': '[true, False, TRUE, false]',
        'legacy-booleans': '[yes, No, ON, off]',
        'signed-integers': '[-42, 0, +17]',
        'decimal-fractions': '[3.25, -0.5, .75]',
        'scientific-notation': '1.5e+3',
        'quoted-numbers': "['001', \"12\", 'true', 'null']",
        'single-quote-escape': "'it''s fine'",
        'double-quote-escapes': r'"line\nnext\t\u03bb"',
        'plain-url': 'link: https://example.org/path',
        'quoted-indicators': '"a: # b, [c]"',
    },
    'Block collections': {
        'block-sequence': '- red\n- green\n- blue',
        'block-mapping': 'name: local\nport: 8080',
        'nested-mapping': 'server:\n  host: local\n  port: 80\nactive: true',
        'nested-sequence': 'items:\n  - a\n  - b\ntotal: 2',
        'indentless-sequence': 'items:\n- a\n- b\ntotal: 2',
        'nested-aligned-items': 'root:\n  items:\n  - name: local\n    port: 80\n  -\n  active: true',
        'compact-mappings': '- name: a\n  id: 1\n- name: b\n  id: 2',
        'compact-sequences': '- - a\n  - b\n- - c',
        'empty-values': 'missing:\npresent: ok',
        'empty-list-item': '-\n- value',
        'quoted-keys': "'key: one': 3\n\"key # two\": 4",
    },
    'Flow collections': {
        'empty-collections': '[[], {}]',
        'nested-flow': '{name: x, data: [1, {item: ok}]}',
        'quoted-delimiters': "['a,b', 'a:b', '#', '[]']",
        'trailing-commas': '[1, 2, {a: b,},]',
        'json-mapping': '{"title":"test","flags":[true,false]}',
        'flow-in-block': 'items:\n  - [1, 2]\n  - {key: value}',
    },
    'Invalid input': {
        'multiple-documents': '---\na\n---\nb',
        'content-after-end': 'a\n...\nb',
        'tab-indentation': 'a:\n\tb: 3',
        'invalid-dedent': 'a:\n    b: 1\n  c: 2',
        'mixed-root-collections': '- item\nkey: value',
        'missing-colon': 'a: b\nc',
        'unclosed-sequence': '[a, b',
        'mismatched-brackets': '[a, b}',
        'empty-flow-entry': '[1,,2]',
        'unclosed-quote': "'abc",
        'invalid-escape': r'"\q"',
        'unknown-tag': '!unknown value',
        'undefined-alias': '*missing',
        'nul-byte': 'x: a\x00b',
    },
}


def matches(actual, expected):
    # JSON has one number type. Keep booleans distinct even inside collections.
    if isinstance(expected, (int, float)) and not isinstance(expected, bool):
        return type(actual) in (int, float) and actual == expected
    if type(actual) is not type(expected):
        return False
    if isinstance(expected, dict):
        return actual.keys() == expected.keys() and all(matches(actual[k], v) for k, v in expected.items())
    if isinstance(expected, list):
        return len(actual) == len(expected) and all(matches(a, b) for a, b in zip(actual, expected))
    return actual == expected


def refresh():
    import yaml
    if yaml.__version__ != '6.0.2':
        raise ValueError('Refresh requires PyYAML 6.0.2')
    rows = []
    for category, cases in CASES.items():
        for key, text in cases.items():
            try:
                expected = {'value': yaml.safe_load(text)}
            except yaml.YAMLError:
                expected = {'error': 'ValueError'}
            if ('error' in expected) != (category == 'Invalid input'):
                raise ValueError(key)
            rows.append(dict(id=key, category=category, name=key.replace('-', ' ').capitalize(),
                             input=text, expected=expected))
    DATA.write_text(json.dumps(rows, ensure_ascii=False, indent=2) + '\n')
