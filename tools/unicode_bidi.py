"""Make the tables of src/ui/bidi.c from the files of Unicode 17.
Run: python3 -I tools/unicode_bidi.py DIRECTORY, which has DerivedBidiClass.txt, BidiBrackets.txt
and DerivedJoiningType.txt of https://www.unicode.org/Public/17.0.0/ucd/ and its folder extracted.
Then tools/format.py src/ui/bidi_data.h."""
import hashlib
from pathlib import Path
import sys

NAMES = ('L R AL EN ES ET AN CS NSM BN B S WS ON LRE LRO RLE RLO PDF LRI RLI FSI PDI').split()
LONG = {'Left_To_Right': 'L', 'Right_To_Left': 'R', 'Arabic_Letter': 'AL', 'European_Terminator': 'ET',
        'Boundary_Neutral': 'BN'}
JOINING = {'D': 3, 'C': 3, 'R': 1, 'L': 2, 'T': 4}
FILES = {
    'DerivedBidiClass.txt': '4867b4b7f0731ed1bfcd34cc6251211ff1542541fce0734b6fbda139ee80b3a4',
    'BidiBrackets.txt': 'dadbaf38a0d0246e5b805bf8725cb81b7c621f93d030595635f5ba2c2f179428',
    'DerivedJoiningType.txt': 'f39ebe974825d6736aee15582250307aa532b2cfab3caf3f86bd23fddc9c5c4d',
}


def span(text):
    ends = text.strip().split('..')
    return int(ends[0], 16), int(ends[-1], 16)


def table(values):
    """The places where the value changes, as code point << 8 | value."""
    rows, last = [], 0
    for point, value in enumerate(values):
        if value != last:
            rows.append(point << 8 | value)
            last = value
    return rows


def printed(name, rows):
    lines = [f'static const uint32_t {name}[] = {{']
    for at in range(0, len(rows), 7):
        lines.append('    ' + ' '.join(f'0x{row:x},' for row in rows[at:at + 7]))
    return '\n'.join(lines + ['};\n'])


def main():
    folder, texts = Path(sys.argv[1]), {}
    for name, digest in FILES.items():
        raw = (folder / name).read_bytes()
        if hashlib.sha256(raw).hexdigest() != digest:
            raise SystemExit(f'{name} is not that of Unicode 17')
        texts[name] = raw.decode().splitlines()
    kinds, joins = [0] * 0x110000, [0] * 0x110000
    for line in texts['DerivedBidiClass.txt']:
        if line.startswith('# @missing:'):
            points, name = line[11:].split(';')
            name = LONG[name.strip()]
        elif line and line[0] != '#':
            points, name = line.split('#')[0].split(';')
            name = name.strip()
        else:
            continue
        first, last = span(points)
        kinds[first:last + 1] = [NAMES.index(name)] * (last + 1 - first)
    for line in texts['DerivedJoiningType.txt']:
        if line and line[0] != '#':
            points, name = line.split('#')[0].split(';')
            first, last = span(points)
            joins[first:last + 1] = [JOINING[name.strip()]] * (last + 1 - first)
    pairs = []
    for line in texts['BidiBrackets.txt']:
        if line and line[0] != '#':
            point, pair, side = (part.strip() for part in line.split('#')[0].split(';'))
            if side != 'n':
                pairs.append(f'    {{0x{int(point, 16):x}, 0x{int(pair, 16):x}, {int(side == "o")}}},')
    notice = (Path(__file__).resolve().parents[1] / 'src/ui/text_words.h').read_text()
    notice = notice[notice.index(' * UNICODE LICENSE V3'):notice.index('*/')]
    out = ['/* Unicode 17.0.0 Bidi_Class, Bidi_Paired_Bracket and Joining_Type data, made by',
           ' * tools/unicode_bidi.py. Copyright 2025 Unicode, Inc.',
           ' * https://www.unicode.org/Public/17.0.0/ucd/', ' *', notice.rstrip(' ') + ' */',
           '#ifndef ZIRAN_BIDI_DATA_H', '#define ZIRAN_BIDI_DATA_H', '#include <stdint.h>', '',
           '/* A code point << 8 and the BidiType from there on. */', printed('bidi_types', table(kinds)),
           'enum { JOINS_NONE, JOINS_BEFORE, JOINS_AFTER, JOINS_ACROSS = 4 };', '',
           '/* A code point << 8 and the sides on which letters connect from there on. */',
           printed('bidi_joining', table(joins)),
           'static const struct {', '  uint32_t point, pair;', '  int opens;', '} bidi_brackets[] = {',
           *pairs, '};', '', '#endif', '']
    print('\n'.join(out), end='')


main()
