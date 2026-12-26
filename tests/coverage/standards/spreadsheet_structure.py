"""Compare the checked OOXML part readers with pinned XMLSchema decisions."""
import ctypes as ct
import gzip
from hashlib import sha256
import io
import json
from pathlib import Path
import subprocess
import zipfile

from spreadsheet_xsd import DATA, HEADER

ROOT = HEADER.parents[2]
SOURCES = ['src/documents/xlsx_structure.c', 'modules/spreadsheet/xml.c',
           'modules/zip/archive.c', 'modules/zip/deflate.c']


def inputs():
    return [Path(__file__), Path(__file__).with_name('spreadsheet_xsd.py'), DATA, HEADER,
            HEADER.with_name('ooxml_placement.h'), HEADER.with_name('ooxml_structure.h'),
            HEADER.with_name('xlsx_structure.h'), *(ROOT / path for path in SOURCES)]


class Placement(ct.Structure):
    _fields_ = [('parent', ct.c_char * 128), ('member', ct.c_char * 128), ('attribute', ct.c_int)]


def build(folder, profile='xlsx', sources=SOURCES):
    library = Path(folder) / f'{profile}.so'
    exports = Path(folder) / f'{profile}.map'
    exports.write_text(f'{{ global: {profile}_check_part; local: *; }};')
    subprocess.run(['cc', '-std=c99', '-O2', '-Wall', '-Wextra', '-Werror', '-fPIC',
                    '-ffunction-sections', '-fdata-sections', '-shared', '-Wl,--gc-sections,-z,defs',
                    f'-Wl,--version-script={exports}', *sources, '-o', str(library)], cwd=ROOT, check=True)
    check = getattr(ct.CDLL(str(library)), profile + '_check_part')
    check.argtypes = [ct.c_char_p, ct.c_size_t, ct.c_char_p, ct.POINTER(Placement)]
    return check


def package(xml, part='xl/part.xml'):
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, 'w') as archive:
        archive.writestr(zipfile.ZipInfo(part), xml.encode())
    return buf.getvalue()


def observe(check, raw, part='xl/part.xml'):
    issue = Placement()
    status = check(raw, len(raw), part.encode(), ct.byref(issue))
    if status:
        return 'accepted' if status == 1 else 'unreadable'
    kind = 'attribute' if issue.attribute else 'element'
    return f'rejected {kind} {issue.member.decode()} under {issue.parent.decode()}'


def execute(folder, results, artifacts, suite='xlsx', data=DATA):
    profile = 'xlsx' if suite == 'xlsx' else 'ooxml'
    part = {'xlsx': 'xl', 'docx': 'word', 'pptx': 'ppt'}[suite] + '/part.xml'
    check = build(folder, profile, [f'src/documents/{profile}_structure.c', *SOURCES[1:]])
    if profile == 'ooxml':
        artifacts['placement-reader'] = sha256((Path(folder) / 'ooxml.so').read_bytes()).hexdigest()
    digests = set()
    seen = {r['feature'] for r in results}
    with gzip.open(data, 'rt') as examples:
        for line in examples:
            row = json.loads(line)
            if profile == 'ooxml' and row.pop(0) != suite:
                continue
            feature, owner, *documents = row
            if feature in seen:
                continue
            field = feature.rsplit('/', 1)[1].replace(':', ' ')
            expected = ['accepted', f'rejected {field} under themeManager', f'rejected {field} under {owner}']
            packages = [package(xml, part) for xml in documents]
            actual = [observe(check, raw, part) for raw in packages]
            key = feature + '/placement'
            artifacts[key] = sha256(b''.join(sha256(raw).digest() for raw in packages)).hexdigest()
            if profile == 'ooxml' and artifacts[key] in digests:
                raise ValueError(f'{suite}: duplicate placement evidence for {key}')
            digests.add(artifacts[key])
            seen.add(feature)
            state = 'pass' if actual == expected else 'fail'
            detail = (f'{suite.upper()} part placement for {field} under {owner} (valid, moved, foreign namespace). '
                      f'Expected {expected!r}\nObserved {actual!r}')
            results.append(dict(id=key, feature=feature, status=state, backends={'c99/native': state}, detail=detail))
