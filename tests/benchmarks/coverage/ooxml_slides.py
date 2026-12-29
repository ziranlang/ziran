"""Compare native presentation text extraction with the same ZIP and XML readers."""
from ctypes import CDLL, POINTER, byref, c_char_p, c_int, c_size_t, c_void_p, string_at
from io import BytesIO
from pathlib import Path
from statistics import median
import subprocess
import sys
import tempfile
from time import process_time_ns
from zipfile import ZipFile, ZipInfo

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tests/coverage/standards'))
import ooxml_readers as reader

BEFORE = '7959c8a48b7eb12345c58df5d9129561319135c1'
FREE = CDLL(None).free
FREE.argtypes = [c_void_p]
FREE.restype = None


def deck(count, duplicate=False):
    # Derive independent slide IDs, relationships and content from one OPC fixture.
    with ZipFile(BytesIO(reader.package('pptx', 'text', False)[0])) as archive:
        parts = {path: archive.read(path).decode() for path in archive.namelist()}
    slide = parts.pop('ppt/slides/custom1.xml')
    prefix, text = slide.split('<d:t>')
    _, suffix = text.split('</d:t>')
    ids, links, types, expected = [], [], [], []
    for i in range(count):
        path = f'slides/item{i}.xml'
        rid = f'r{i}'
        ids.append(f'<s:sldId id="{256+i}" r:id="{rid}"/>')
        links.append(f'<Relationship Id="{rid}" Type="{reader.TRANS}officeDocument/2006/relationships/slide" Target="{path}"/>')
        types.append(f'<Override PartName="/ppt/{path}" ContentType="application/vnd.openxmlformats-officedocument.presentationml.slide+xml"/>')
        expected.append(f'page {i}')
        parts['ppt/' + path] = f'{prefix}<d:t>{expected[-1]}</d:t>{suffix}'
    if duplicate:
        # All slides still resolve. Only the repeated relationship ID is invalid.
        links.append(links[0])

    def replace(path, start, end, entries):
        text = parts[path]
        parts[path] = text[:text.index(start)] + ''.join(entries) + text[text.index(end):]

    replace('ppt/presentation.xml', '<s:sldId ', '</s:sldIdLst>', reversed(ids))
    replace('ppt/_rels/presentation.xml.rels', '<Relationship ', '</Relationships>', links)
    replace('[Content_Types].xml', '<Override PartName="/ppt/slides/', '</Types>', types)
    output = BytesIO()
    with ZipFile(output, 'w') as archive:
        for path, xml in parts.items():
            archive.writestr(ZipInfo(path), xml.encode())
    return output.getvalue(), None if duplicate else '\f'.join(reversed(expected)).encode()


def build(folder, revision):
    unit, *shared = reader.SOURCES
    source = (subprocess.check_output(['git', 'show', f'{revision}:{unit}'], cwd=ROOT)
              if revision else (ROOT / unit).read_bytes())
    lib = Path(folder) / ('before.so' if revision else 'current.so')
    exports = lib.with_suffix('.map')
    exports.write_text('{ global: ziran_ooxml_text; local: *; };')
    subprocess.run(['cc', '-std=c99', '-O2', '-fPIC', '-shared', '-ffunction-sections',
                    f'-Wl,--gc-sections,--no-undefined,--version-script={exports}', '-Isrc/documents', *shared,
                    '-x', 'c', '-', '-o', lib], input=source, cwd=ROOT, check=True)
    extract = CDLL(str(lib)).ziran_ooxml_text
    extract.argtypes = [c_char_p, c_size_t, c_int, POINTER(c_void_p)]
    extract.restype = c_int
    return extract


def timed(extract, raw, expected, repeats=1):
    text = c_void_p()
    start = process_time_ns()
    for _ in range(repeats):
        ok = extract(raw, len(raw), 1, byref(text))
        try:
            if ok != (expected is not None) or (string_at(text) if text.value else None) != expected:
                raise ValueError('Slide text, order or rejection differs')
        finally:
            FREE(text)
    return (process_time_ns() - start) / repeats / 1000


def main():
    with tempfile.TemporaryDirectory() as folder:
        readers = [build(folder, BEFORE), build(folder, None)]
        for extract in readers:
            timed(extract, *deck(1019, duplicate=True))
        for count, repeats in [(2, 1000), (128, 32), (1020, 4)]:
            raw, expected = deck(count)
            samples = [[], []]
            for run in range(9):
                for index in (run % 2, 1 - run % 2):
                    samples[index].append(timed(readers[index], raw, expected, repeats))
            before, after = map(median, samples)
            print(f'{count} slides, median CPU per deck: {before:.1f} -> {after:.1f} us ({before/after:.2f}x)')


if __name__ == '__main__':
    main()
