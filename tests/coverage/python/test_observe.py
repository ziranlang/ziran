"""Exercise direct-call attribution using real standard library calls and a private Tk display."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from observe import observe, verified_calls


class ObservationTests(unittest.TestCase):
    def test_only_called_names_on_the_selected_receiver(self):
        source = '''
import tkinter as tk

def check(widget, other):
    widget.winfo_name
    if False:
        widget.pack()
    other.getint('3')
    widget.getboolean('0')
    widget.getboolean('1')
    widget.getdouble('1.25')

# Use an actual Tcl interpreter without a Tk display.
interp = tk.Tcl()
check(interp, interp)
'''
        self.assertEqual(observe(source, 'calls.py', 'widget'), [
            'stdlib.tkinter.Tk.getboolean', 'stdlib.tkinter.Tk.getdouble'])

    def test_pickle_tracks_the_actual_constructor(self):
        source = '''
import io, pickle, _pickle
from pickle import Unpickler as Reader
stream = io.BytesIO()
writer = pickle.Pickler(stream)
private = _pickle.Pickler(stream)
writer.dump(17)
private.clear_memo()
stream.seek(0)
reader = Reader(stream)
reader.load()
_ = writer.bin, private.fast, reader.memo
writer = private
writer.clear_memo()
if False:
    reader.find_class('builtins', 'int')
'''
        self.assertEqual(observe(source, 'pickle_origin.py', '@stdlib'), [
            'stdlib._pickle.Pickler', 'stdlib._pickle.Pickler.clear_memo',
            'stdlib.io.BytesIO', 'stdlib.io.BytesIO.seek', 'stdlib.pickle.Pickler',
            'stdlib.pickle.Pickler.dump', 'stdlib.pickle.Unpickler',
            'stdlib.pickle.Unpickler.load'])
        self.assertEqual(observe(source, 'pickle_origin.py', '@reads'), [
            'stdlib._pickle.Pickler.fast', 'stdlib.pickle.Pickler.bin',
            'stdlib.pickle.Unpickler.memo'])

    def test_failed_pickle_constructor_keeps_private_receiver(self):
        source = '''
import io, pickle, _pickle
stream = io.BytesIO()
writer = _pickle.Pickler(stream)
try:
    writer = pickle.Pickler(None)
except TypeError:
    pass
writer.dump(3)
_ = writer.bin
'''
        calls = observe(source, 'pickle_failed.py', '@stdlib')
        self.assertIn('stdlib._pickle.Pickler.dump', calls)
        self.assertNotIn('stdlib.pickle.Pickler.dump', calls)
        self.assertEqual(observe(source, 'pickle_failed.py', '@reads'), [
            'stdlib._pickle.Pickler.bin'])

    def test_blake2_requires_a_real_hashlib_constructor(self):
        source = '''
import hashlib
import _blake2
from hashlib import blake2s as small

public = hashlib.blake2b(digest_size=32)
second = small()
private = _blake2.blake2b()
public.update(b'data')
second.digest()
private.copy()
values = public.name, second.block_size, private.digest_size
class Shadow:
    blake2s = _blake2.blake2s
hashlib = Shadow()
other = hashlib.blake2s()
other.hexdigest()
value = other.name
'''
        self.assertEqual(observe(source, 'blake.py', '@stdlib'), [
            'stdlib._blake2.blake2b', 'stdlib._blake2.blake2b.copy',
            'stdlib._blake2.blake2s.hexdigest', 'stdlib.hashlib.blake2b',
            'stdlib.hashlib.blake2b.update', 'stdlib.hashlib.blake2s',
            'stdlib.hashlib.blake2s.digest'])
        self.assertEqual(observe(source, 'blake.py', '@reads'), [
            'stdlib._blake2.blake2b.digest_size', 'stdlib._blake2.blake2s.name',
            'stdlib.hashlib.blake2b.name', 'stdlib.hashlib.blake2s.block_size'])

    def test_public_constructor_aliases(self):
        source = '''
import tkinter as tk
from tkinter import ttk
from types import SimpleNamespace

root = tk.Tk()
def check(widget):
    widget.winfo_name()
    if False:
        widget.pack()

if False:
    check(ttk.PanedWindow(root))
check(ttk.LabelFrame(root))
check(ttk.Labelframe(root))
check(ttk.Panedwindow(root))

def shadowed(ttk):
    check(ttk.PanedWindow(root))

shadowed(SimpleNamespace(PanedWindow=ttk.Panedwindow))
# A different namespace cannot establish use of the public alias.
ttk = SimpleNamespace(PanedWindow=ttk.Panedwindow)
check(ttk.PanedWindow(root))
root.destroy()
'''
        here = Path(__file__).resolve().parent
        environment = {**os.environ, 'HARMONY_DESKTOP_RECOVERY': '0'}
        for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
            environment.pop(key, None)
        with tempfile.TemporaryDirectory() as directory:
            script = Path(directory) / 'aliases.py'
            output = Path(directory) / 'calls.json'
            script.write_text(source)
            subprocess.run([here.parents[2] / 'tools/private-display', sys.executable, '-I',
                            here / 'observe.py', script, 'widget', output], check=True,
                           env=environment, timeout=30)
            self.assertEqual(json.loads(output.read_text()), [
                'stdlib.tkinter.ttk.LabelFrame.winfo_name',
                'stdlib.tkinter.ttk.Labelframe.winfo_name',
                'stdlib.tkinter.ttk.Panedwindow.winfo_name'])

    def test_named_tuple_fields_require_a_successful_read_on_the_exported_class(self):
        source = """
from collections import namedtuple
from urllib.parse import urlsplit

class Local(namedtuple('Local', 'hostname scheme')):
    pass

parts = urlsplit('https://example.org:bad/page?x=1')
parts.scheme
if False:
    value = parts.query
value = parts.path
try:
    invalid = parts.port
except ValueError:
    pass
local = Local('other.example', 'http')
ignored = local.scheme
"""
        self.assertEqual(observe(source, 'url.py', '@reads'), ['stdlib.urllib.parse.SplitResult.path'])

    def test_only_successful_data_descriptor_reads(self):
        source = """
from datetime import date
from pathlib import PurePosixPath

class Fake:
    @property
    def year(self):
        return 2026

for value in (date(2026, 4, 1), Fake()):
    year = value.year
value = date(2026, 4, 1)
value.month
if False:
    day = value.day
method = value.replace
path = PurePosixPath('src/file.c')
assert path.suffix == '.c'
view = memoryview(b'abc')
size = view.nbytes
view.release()
try:
    broken = view.format
except ValueError:
    pass
"""
        self.assertEqual(observe(source, 'reads.py', '@reads'), [
            'builtin.memoryview.nbytes', 'stdlib.datetime.date.year',
            'stdlib.pathlib.PurePosixPath.suffix'])

    def test_cached_property_requires_a_new_cache_entry(self):
        source = """
import ipaddress

net = ipaddress.IPv4Network('192.0.2.0/24')
vars(net)['broadcast_address'] = 'overridden'
assert net.broadcast_address == 'overridden'
assert str(net.hostmask) == '0.0.0.255'
iface = ipaddress.IPv6Interface('2001:db8::1/64')
getattr(iface, 'hostmask')
mask = iface.hostmask
"""
        self.assertEqual(observe(source, 'cached.py', '@reads'), [
            'stdlib.ipaddress.IPv4Network.hostmask'])

    def test_unexecuted_read_fails(self):
        source = """# Covers: builtin.memoryview
# Reads: builtin.memoryview.format
view = memoryview(b'abc')
size = view.nbytes
"""
        with self.assertRaisesRegex(ValueError, 'Invalid or unexecuted reads'):
            verified_calls(source, 'reads.py', observe(source, 'reads.py', '@reads'), '# Reads: ')

    def test_library_dispatch(self):
        source = '''
import array as numbers
import os.path
from collections import Counter as Frequencies
from io import BytesIO
from statistics import mean as average

values = numbers.array('i', [1, 2])
values.append(3)
values.reverse
if False:
    values.clear()
buffer = BytesIO()
buffer.write(b'input')
counts = Frequencies('abc')
counts.update('b')
counts.get('b')
assert average(values) == 2
assert os.path.join('a', 'b') == 'a/b'
'''
        self.assertEqual(observe(source, 'library.py', '@stdlib'), [
            'stdlib.array.array', 'stdlib.array.array.append', 'stdlib.collections.Counter',
            'stdlib.collections.Counter.get', 'stdlib.collections.Counter.update',
            'stdlib.io.BytesIO', 'stdlib.io.BytesIO.write', 'stdlib.os.path.join',
            'stdlib.statistics.mean'])

    def test_inherited_static_method_requires_dispatch(self):
        source = """
from tkinter import EventType

code = EventType.VirtualEvent
code.maketrans('35', 'xy')
code.lower
"""
        self.assertEqual(observe(source, 'event.py', '@stdlib'), [
            'stdlib.tkinter.EventType.maketrans'])

    def test_asyncio_reexports_require_the_concrete_public_class(self):
        source = """
import asyncio

class Custom(asyncio.Queue):
    pass

queue = asyncio.LifoQueue(3)
queue.put_nowait(5)
size = queue.maxsize
queue.get_nowait
other = Custom()
other.empty()
limit = other.maxsize
"""
        self.assertEqual(observe(source, 'queues.py', '@stdlib'), [
            'stdlib.asyncio.LifoQueue', 'stdlib.asyncio.LifoQueue.put_nowait'])
        self.assertEqual(observe(source, 'queues.py', '@reads'), [
            'stdlib.asyncio.LifoQueue.maxsize'])

    def test_parser_alias_follows_the_executed_factory_and_instance(self):
        source = """
import pyexpat
from xml.parsers import expat
from io import BytesIO

first = pyexpat.ParserCreate()
second = expat.ParserCreate()
other = first
first = second
first.ParseFile(BytesIO(b'<a/>'))
other.Parse('<r/>', True)
line = other.CurrentLineNumber
byte = first.CurrentByteIndex
if False:
    other.ParseFile(BytesIO(b''))
second.CurrentColumnNumber
create = pyexpat.ParserCreate
class Fake:
    def ParserCreate(self): return create()

pyexpat = Fake()
third = pyexpat.ParserCreate()
third.Parse('<ignored/>', True)
ignored = third.CurrentByteIndex
"""
        self.assertEqual(observe(source, 'expat.py', '@stdlib'), [
            'stdlib.io.BytesIO', 'stdlib.pyexpat.ParserCreate', 'stdlib.pyexpat.XMLParserType.Parse',
            'stdlib.xml.parsers.expat.ParserCreate', 'stdlib.xml.parsers.expat.XMLParserType.ParseFile'])
        self.assertEqual(observe(source, 'expat.py', '@reads'), [
            'stdlib.pyexpat.XMLParserType.CurrentLineNumber',
            'stdlib.xml.parsers.expat.XMLParserType.CurrentByteIndex'])

    def test_system_random_requires_the_executed_secrets_constructor(self):
        source = """
import random
import secrets
from secrets import SystemRandom as Source

base = random.SystemRandom()
secure = Source()
saved = secure
secure = base
secure.getrandbits(3)
saved.randbytes(2)
if False:
    saved.random()
class Lookalike:
    SystemRandom = random.SystemRandom
secrets = Lookalike()
other = secrets.SystemRandom()
other.seed(4)
"""
        self.assertEqual(observe(source, 'system.py', '@stdlib'), [
            'stdlib.random.SystemRandom', 'stdlib.random.SystemRandom.getrandbits',
            'stdlib.random.SystemRandom.seed', 'stdlib.secrets.SystemRandom',
            'stdlib.secrets.SystemRandom.randbytes'])

    def test_json_encoder_matches_only_the_public_encoder_class(self):
        source = """
import json
encoder = json.JSONEncoder()
encoder.encode(['test'])
class Custom(json.JSONEncoder):
    pass
other = Custom()
list(other.iterencode(3))
"""
        self.assertEqual(observe(source, 'encoder.py', '@stdlib'), [
            'stdlib.json.JSONEncoder', 'stdlib.json.JSONEncoder.encode'])

    def test_json_decoder_requires_the_public_class_and_an_executed_method(self):
        source = """
import json
decoder = json.JSONDecoder()
decoder.raw_decode('42!')
if False:
    decoder.decode('false')
class Custom(json.JSONDecoder):
    pass
other = Custom()
other.decode('1')
"""
        self.assertEqual(observe(source, 'decoder.py', '@stdlib'), [
            'stdlib.json.JSONDecoder', 'stdlib.json.JSONDecoder.raw_decode'])

    def test_contextvars_checks_the_public_export_and_receiver(self):
        source = """
import contextvars
key = contextvars.ContextVar('key')
token = key.set('value')
name = key.name
var = token.var
if False:
    key.reset(token)
class Fake:
    def get(self): return None
key = Fake()
key.get()
"""
        self.assertEqual(observe(source, 'context.py', '@stdlib'), [
            'stdlib.contextvars.ContextVar', 'stdlib.contextvars.ContextVar.set'])
        self.assertEqual(observe(source, 'context.py', '@reads'), [
            'stdlib.contextvars.ContextVar.name', 'stdlib.contextvars.Token.var'])

    def test_types_aliases_require_concrete_identity_and_executed_operations(self):
        source = """
import types
import sys

proxy = types.MappingProxyType({'x': 1})
proxy.get('x')
proxy.keys
class mappingproxy:
    __module__ = 'builtins'
    def values(self): return []

other = mappingproxy()
other.values()
frame = sys._getframe()
code = frame.f_code
name = code.co_name
frame.f_lineno
if False:
    expired = frame.f_back
"""
        self.assertEqual(observe(source, 'aliases.py', '@stdlib'), [
            'stdlib.sys._getframe', 'stdlib.types.MappingProxyType',
            'stdlib.types.MappingProxyType.get'])
        self.assertEqual(observe(source, 'aliases.py', '@reads'), [
            'stdlib.types.CodeType.co_name', 'stdlib.types.FrameType.f_code'])

    def test_cell_reads_require_the_original_type_and_a_value(self):
        source = """
import types

class cell:
    __module__ = 'builtins'
    cell_contents = 3

fake = cell()
a = fake.cell_contents
real = types.CellType()
try:
    b = real.cell_contents
except ValueError:
    pass
real.cell_contents = 4
original = types.CellType
try:
    types.CellType = cell
    c = real.cell_contents
finally:
    types.CellType = original
"""
        self.assertEqual(observe(source, 'cells.py', '@reads'), [])
        self.assertEqual(observe(source + 'd = real.cell_contents\n', 'cells.py', '@reads'),
                         ['stdlib.types.CellType.cell_contents'])

    def test_coroutine_and_async_generator_aliases_require_real_instances(self):
        source = """
import types

async def run():
    return 42
async def values():
    yield 3
class coroutine:
    __module__ = 'builtins'
    cr_running = False
class async_generator:
    __module__ = 'builtins'
    ag_running = False

fake = coroutine()
other = async_generator()
a = fake.cr_running
b = other.ag_running
coro = run()
stream = values()
try:
    origin = coro.cr_origin
    code = coro.cr_code
    gen_code = stream.ag_code
    stream.ag_frame
    if False:
        frame = coro.cr_frame
    original = types.CoroutineType
    try:
        types.CoroutineType = coroutine
        running = coro.cr_running
    finally:
        types.CoroutineType = original
finally:
    coro.close()
"""
        self.assertEqual(observe(source, 'async_types.py', '@reads'), [
            'stdlib.types.AsyncGeneratorType.ag_code', 'stdlib.types.CoroutineType.cr_code',
            'stdlib.types.CoroutineType.cr_origin'])

    def test_struct_methods_require_the_exported_receiver(self):
        source = """
import struct

class Derived(struct.Struct):
    pass

record = struct.Struct('>i')
record.pack(41)
size = record.size
other = Derived('>i')
other.unpack(b'1234')
text = other.format
"""
        self.assertEqual(observe(source, 'record.py', '@stdlib'), [
            'stdlib.struct.Struct', 'stdlib.struct.Struct.pack'])
        self.assertEqual(observe(source, 'record.py', '@reads'), [
            'stdlib.struct.Struct.size'])

    def test_posix_records_use_public_os_identity(self):
        source = """
import os

record = os.times_result((4, 3, 2, 1, 0))
record.count(4)
value = record.elapsed
record.user
if False:
    record.index(3)
"""
        self.assertEqual(observe(source, 'times.py', '@stdlib'), [
            'stdlib.os.times_result', 'stdlib.os.times_result.count'])
        self.assertEqual(observe(source, 'times.py', '@reads'), [
            'stdlib.os.times_result.elapsed'])

    def test_zip_path_attributes_require_an_exported_path(self):
        source = """
from zipfile import Path, ZipFile
from io import BytesIO

class Derived(Path):
    pass

with ZipFile(BytesIO(), 'w') as archive:
    entry = Path(archive, 'report.txt')
    name = entry.stem
    entry.is_file()
    other = Derived(archive, 'other.zip')
    suffix = other.suffix
    other.is_dir()
"""
        self.assertEqual(observe(source, 'archive.py', '@reads'), ['stdlib.zipfile.Path.stem'])
        self.assertEqual(observe(source, 'archive.py', '@stdlib'), [
            'stdlib.io.BytesIO', 'stdlib.zipfile.Path', 'stdlib.zipfile.Path.is_file',
            'stdlib.zipfile.ZipFile'])

    def test_public_path_class_requires_concrete_receiver(self):
        source = """
from pathlib import PurePosixPath

class Custom(PurePosixPath):
    pass

plain = PurePosixPath('src')
plain.joinpath('app.py')
other = Custom('src')
other.with_suffix('.txt')
"""
        self.assertEqual(observe(source, 'paths.py', '@stdlib'), [
            'stdlib.pathlib.PurePosixPath', 'stdlib.pathlib.PurePosixPath.joinpath'])

    def test_no_credit_for_shadowed_modules_or_lookalikes(self):
        source = '''
import statistics as stats
from statistics import mean
from types import SimpleNamespace

class Counter:
    def update(self, value):
        return value

def check(stats, mean):
    stats.mean([1, 2])
    mean([3, 4])
    data = Counter()
    data.update('a')

check(SimpleNamespace(mean=mean), sum)
'''
        self.assertEqual(observe(source, 'shadows.py', '@stdlib'), ['stdlib.types.SimpleNamespace'])

    def test_missing_duplicate_and_unexecuted_calls_fail(self):
        for claim in ('', 'stdlib.array', 'stdlib.array.array.append',
                      'stdlib.array.array stdlib.array.array'):
            with self.subTest(claim=claim), self.assertRaisesRegex(ValueError, 'Invalid or unexecuted'):
                verified_calls('# Covers: stdlib.array\n# Calls: ' + claim,
                               'targets.py', ['stdlib.array.array'])

    def test_no_credit_for_loaded_methods(self):
        with self.assertRaisesRegex(ValueError, 'No calls observed'):
            observe('import tkinter as tk\nwidget = tk.Tcl()\nmethod = widget.winfo_name',
                    'unused.py', 'widget')


if __name__ == '__main__':
    unittest.main()
