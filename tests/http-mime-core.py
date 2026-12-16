#!/usr/bin/env python3
"""Exercise the standalone HTTP MIME header with caller-owned CPython tables."""
import argparse
import ctypes as c
import io
import mimetypes
from pathlib import Path
import subprocess
import tempfile


class Span(c.Structure):
    _fields_ = [('data', c.c_void_p), ('len', c.c_size_t)]

    def text(self):
        if self.data:
            return c.string_at(self.data, self.len).decode()
        return None


class Result(c.Structure):
    _fields_ = [('type', Span), ('encoding', Span)]


Lookup = c.CFUNCTYPE(c.c_int, c.c_void_p, c.c_int, Span, c.POINTER(Span))
Emit = c.CFUNCTYPE(c.c_int, c.c_void_p, Span, Span)


def check(lib):
    lib.resolve.argtypes = [Span, Lookup, c.POINTER(Result)]
    lib.parse.argtypes = [Span, Emit]
    # No system database in the oracle. The C header receives every mapping
    # through lookup, including aliases and encodings.
    mimetypes.knownfiles = []
    mimetypes.init()
    ref = mimetypes.MimeTypes()
    ref.add_type('text/café😀', '.café😀')
    ref.add_type('text/x-large', '.' + 'z' * 8192)
    ref.suffix_map.update({'.bundle': '.TGZ', '.gzip': '.gz'})
    maps = [ref.types_map[True], ref.encodings_map, ref.suffix_map]
    storage = []

    def span(text):
        data = text.encode()
        buf = c.create_string_buffer(data + b'!')  # a non-NUL byte past the span
        storage.append(buf)
        return Span(c.addressof(buf), len(data))

    @Lookup
    def lookup(ctx, kind, key, out):
        value = maps[kind].get(key.text())
        if value is None:
            return 0
        out[0] = span(value)
        return 1

    paths = ['', '/', '.', '..', '...', 'file.', '.png', '...txt', '.a.TXT',
             'file..gz', 'dir.png/no-ext', 'dir.png/.gz', 'name.TGZ', '.tgz',
             'name.svgZ', 'name.BUNDLE', 'file.txt.GZIP', 'file.gz.gz', 'a.TAR.Z',
             'x.tar.z', 'x.txt.GZ', 'x.unknown.gz', 'a.unknown', 'x.txt?q=foo',
             'café😀.CAFé😀', 'x.' + 'Z' * 8192, 'folder.a/file.a.BUNDLE']
    paths += ['file' + ext + enc for ext in ref.types_map[True]
              for enc in ('', '.gz', '.Z', '.br')]
    paths += ['file' + ext.upper() for ext in ref.suffix_map]
    for depth in (33, 64, 128):
        for i in range(depth):
            ref.suffix_map[f'.a{depth}-{i}'] = (f'.a{depth}-{i+1}' if i + 1 < depth
                                                else '.tar.gz')
        paths.append(f'x.a{depth}-0')
    ref.suffix_map.update({'.drop': '', '.append': 't', '.slash': '/leaf.TXT',
                           '.hidden': '/.txt', '.join': 'more.tar.gz', '.again': '.drop'})
    paths += ['x.txt.drop.drop', 'x.tx.append', 'x.slash', 'x.hidden', 'x.join',
              'x.gz.drop', 'x.txt.again.again', 'a.b/drop.drop', 'x.txt.drop']
    result = Result()
    for path in paths:
        assert lib.resolve(span(path), lookup, c.byref(result)), path
        actual = result.type.text(), result.encoding.text()
        expected = ref.guess_file_type(path)
        assert actual == expected, (path, expected, actual)
        storage.clear()

    # A caller may map the empty suffix. A dotfile can gain a stem before
    # the next expansion yields a genuine extension.
    ref.suffix_map[''] = '.txt'
    bare = ['', '.', '...', 'dir/', '/..', 'README', '.hidden']
    for path in bare:
        assert lib.resolve(span(path), lookup, c.byref(result)), path
        assert (result.type.text(), result.encoding.text()) == ref.guess_file_type(path)
    del ref.suffix_map['']

    # CPython would loop on these maps. Require an explicit cycle error,
    # including when a prefix grows and the entire path never repeats.
    assert lib.resolve(span('x.tgz'), lookup, c.byref(result))
    ref.suffix_map.update({'.loop': '.LOOP', '.grow': '.more.grow',
                           '.left': '.right', '.right': '.LEFT'})
    failed = Lookup(lambda ctx, kind, key, out: -1 if kind == 0 else lookup(ctx, kind, key, out))
    for path in ['x.grow', 'x.left', 'x.loop', 'x.txt.gz']:
        cb = failed if path == 'x.txt.gz' else lookup
        assert not lib.resolve(span(path), cb, c.byref(result)), path
        assert (result.type.text(), result.encoding.text()) == ('application/x-tar', 'gzip')
    assert not lib.resolve(Span(None, 1), lookup, c.byref(result))
    assert not lib.resolve(span('x.txt'), Lookup(), c.byref(result))
    assert not lib.resolve(span('x.txt'), Lookup(lambda *_: 1), c.byref(result))
    assert not lib.resolve(span('x.txt'), lookup, None)
    assert lib.resolve(Span(None, 0), lookup, c.byref(result))
    assert not result.type.data and not result.encoding.data

    text = ('# header\r\n\ttext/café😀 café😀\tother # tail\rignored\r'
            'a/b\fx#y\vzoë\n\n   # skip\na/b dup dup\nx/y dup\nend last')
    expected = []
    ref.add_type = lambda typ, ext, strict: expected.append((typ, ext[1:]))
    ref.readfp(io.StringIO(text, newline=None))
    actual = []

    @Emit
    def collect(ctx, typ, suffix):
        actual.append((typ.text(), suffix.text()))
        return 1

    assert lib.parse(span(text), collect)
    assert actual == expected, (actual, expected)
    assert not lib.parse(span(text), Emit(lambda *_: 0))
    assert not lib.parse(span(text), Emit())
    assert not lib.parse(Span(None, 1), collect)
    assert lib.parse(Span(None, 0), collect)
    print(f'HTTP MIME C99: {len(paths) + len(bare)} paths, {len(actual)} ordered parser events, '
          'alias depth, errors and ownership passed')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--include', type=Path,
                        default=Path(__file__).resolve().parents[1] / 'modules/http')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='ziran-http-mime-') as directory:
        source = Path(directory) / 'check.c'
        library = source.with_suffix('.so')
        source.write_text('''#include "mime.h"
int resolve(http_mime_span path, http_mime_lookup cb, http_mime_result *out) {
  return http_mime_resolve(path, cb, NULL, out);
}
int parse(http_mime_span text, http_mime_emit cb) {
  return http_mime_parse(text, cb, NULL);
}
''')
        subprocess.run(['cc', '-std=c99', '-pedantic', '-Wall', '-Wextra', '-Werror',
                        '-shared', '-fPIC', '-I', str(args.include), str(source),
                        '-o', str(library)], check=True)
        check(c.CDLL(str(library)))


if __name__ == '__main__':
    main()
