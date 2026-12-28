"""Record direct fixture calls and successful field reads under CPython 3.13.

The ordinary, uninstrumented program supplies the reference stdout. This second
run attributes calls to concrete receiver types, including inherited methods.
It does not count references, untaken branches or calls inside the library.
"""
import ast
from _collections import _tuplegetter
import dis
from functools import cached_property
import json
from pathlib import Path
import sys
import types
from types import (BuiltinMethodType, CodeType, FunctionType, GetSetDescriptorType,
                   MemberDescriptorType, MethodDescriptorType, MethodType, ModuleType)


TYPE_ALIASES = tuple((vars(types)[name], name) for name in
                     ('MappingProxyType', 'FrameType', 'CodeType', 'TracebackType', 'GeneratorType',
                      'CoroutineType', 'AsyncGeneratorType', 'CellType'))


def direct_calls(tree):
    """Map each direct call to its source path and possible imported names."""
    imports = {}
    paths = {}
    for node in ast.walk(tree):
        if isinstance(node, ast.Import):
            for item in node.names:
                root = item.name.split('.')[0]
                imports.setdefault(item.asname or root, set()).add(item.name if item.asname else root)
        elif isinstance(node, ast.ImportFrom) and node.module and not node.level:
            for item in node.names:
                imports.setdefault(item.asname or item.name, set()).add(node.module + '.' + item.name)
        elif isinstance(node, ast.Call):
            parts = []
            value = node.func
            while isinstance(value, ast.Attribute):
                parts.append(value.attr)
                value = value.value
            if isinstance(value, ast.Name):
                position = (node.lineno, node.end_lineno, node.col_offset, node.end_col_offset)
                paths[position] = (value.id, *reversed(parts))
    return paths, imports


def library_call(frame, path, imports, function, first, origins):
    """Require the called object and namespace, not just an imported spelling."""
    root, *suffix = path
    value = frame.f_locals.get(root, frame.f_globals.get(root))
    candidates = imports.get(root, ())
    if isinstance(function, (FunctionType, type)) and function.__module__ == '__main__':
        return None
    if len(candidates) == 1:
        origin, = candidates
        module, _, export = origin.rpartition('.')
        owner = sys.modules.get(module)
        imported = isinstance(owner, ModuleType) and vars(owner).get(export) is value
        if imported or (isinstance(value, ModuleType) and value is sys.modules.get(origin)):
            qualified = origin
            current = value
            for key in suffix:
                if not isinstance(current, ModuleType):
                    break
                current = vars(current).get(key)
                qualified += '.' + key
            else:
                if current is function and qualified.split('.')[0] in sys.stdlib_module_names:
                    return 'stdlib.' + qualified

    # LOAD_ATTR may pass the receiver separately or return a bound method.
    # Require a genuine public class and the very descriptor that ran.
    if len(suffix) != 1 or value is None:
        return None
    name, = suffix
    if isinstance(function, MethodType):
        first, function = function.__self__, function.__func__
    member = public_member(value, name, origins)
    if member is None:
        return None
    target, descriptor = member
    cls = type(value)
    if (isinstance(function, BuiltinMethodType) and function.__self__ is value
            and isinstance(descriptor, MethodDescriptorType)
            and descriptor.__get__(value, cls) == function):
        return target
    if isinstance(descriptor, staticmethod) and descriptor.__func__ is function:
        return target
    if first is value and descriptor is function:
        return target
    return None


def public_member(value, name, origins):
    """Match the exported concrete class without invoking its descriptors."""
    cls = type(value)
    module = cls.__module__
    # Resolve CPython's private implementation modules only when the public
    # package exports the very same concrete class (checked below).
    module = {'_io': 'io', '_struct': 'struct', 'pathlib._local': 'pathlib',
              'posix': 'os', 'zipfile._path': 'zipfile', '_contextvars': 'contextvars',
              'json.encoder': 'json', 'json.decoder': 'json'}.get(module, module)
    if module == '_asyncio' or module.startswith('asyncio.'):
        module = 'asyncio'
    export = cls.__name__
    # Different public factories may return exactly the same concrete type.
    # Retain the object to prevent its ID being reused for another receiver.
    origin = origins.get(id(value))
    if origin is not None and origin[0] is value:
        _, module, export = origin
    # Several concrete built-in types have public aliases only in types.
    # Validate the original identity and the live export before crediting it.
    if module == 'builtins':
        for original, alias in TYPE_ALIASES:
            if cls is original:
                module, export = 'types', alias
                break
    namespace = sys.modules.get(module)
    if (module.split('.')[0] not in sys.stdlib_module_names or not isinstance(namespace, ModuleType)
            or vars(namespace).get(export) is not cls):
        return None
    descriptor = next((vars(base)[name] for base in cls.__mro__ if name in vars(base)), None)
    prefix = 'builtin' if module == 'builtins' else 'stdlib.' + module
    return f'{prefix}.{export}.{name}', descriptor


def attribute_reads(code):
    """Restrict attribution to an unambiguous name followed by LOAD_ATTR."""
    ops = list(dis.get_instructions(code))
    for prev, op, after in zip(ops, ops[1:], ops[2:]):
        if (op.opname == 'LOAD_ATTR' and not op.arg & 1 and not op.is_jump_target
                and prev.opname in ('LOAD_FAST', 'LOAD_NAME', 'LOAD_DEREF', 'LOAD_GLOBAL')
                and after.opname != 'POP_TOP'):
            yield op.offset, (prev.opname, prev.argval, op.argval, after.offset)


def tk_calls(tree, receiver):
    # Keep the spelling at the call site. For example, pack and pack_configure
    # share a function, but calling one does not test the other name.
    methods = {
        (node.lineno, node.end_lineno, node.col_offset, node.end_col_offset): node.func.attr
        for node in ast.walk(tree)
        if isinstance(node, ast.Call) and isinstance(node.func, ast.Attribute)
        and isinstance(node.func.value, ast.Name) and node.func.value.id == receiver
    }
    # Some public ttk constructors have the same class object. Preserve the
    # spelling only for a direct first argument, as in check(ttk.LabelFrame(root)).
    # Match both calls and the exact object passed into the check.
    constructors = {}
    consumers = {}
    for node in ast.walk(tree):
        if not isinstance(node, ast.Call) or not node.args or not isinstance(node.func, ast.Name):
            continue
        arg = node.args[0]
        if (isinstance(arg, ast.Call) and isinstance(arg.func, ast.Attribute)
                and isinstance(arg.func.value, ast.Name) and arg.func.value.id == 'ttk'):
            position = (arg.lineno, arg.end_lineno, arg.col_offset, arg.end_col_offset)
            constructors[position] = arg.func.attr
            consumers[node.lineno, node.end_lineno, node.col_offset, node.end_col_offset] = position
    pending = {}
    aliases = {}

    def target(frame, position, function, first):
        code = frame.f_code
        if position in constructors:
            pending.pop((code, position), None)
            spelling = constructors[position]
            module = sys.modules.get('tkinter.ttk')
            namespace = frame.f_locals.get('ttk', frame.f_globals.get('ttk'))
            if (module is not None and namespace is module and isinstance(function, type)
                    and getattr(module, spelling, None) is function and function.__name__ != spelling):
                pending[code, position] = (function, spelling)
        if position in consumers:
            constructor = pending.pop((code, consumers[position]), None)
            if constructor is not None and type(first) is constructor[0]:
                aliases[id(first)] = (first, constructor[1])
        name = methods.get(position)
        if name is None:
            return
        if isinstance(function, MethodType):
            first, function = function.__self__, function.__func__
        cls = type(first)
        if cls.__module__ not in ('tkinter', 'tkinter.ttk'):
            raise ValueError(f'Unexpected receiver for {name}: {cls}')
        if getattr(cls, name) is not function:
            raise ValueError(f'Unexpected dispatch for {cls}.{name}')
        # Keep the object alive so its identity cannot be reused by another widget.
        spelling = aliases[id(first)][1] if id(first) in aliases else cls.__name__
        return f'stdlib.{cls.__module__}.{spelling}.{name}'

    return target


def observe(source, filename, receiver):
    tree = ast.parse(source, filename)
    reads = receiver == '@reads'
    library = receiver == '@stdlib'
    if library or reads:
        paths, imports = direct_calls(tree)
    else:
        tk_target = tk_calls(tree, receiver)
    program = compile(tree, filename, 'exec')
    tool = sys.monitoring
    slot = tool.COVERAGE_ID
    calls = {}
    loads = {}
    pending = {}
    # Public modules can export the same factory or class. Credit the
    # spelling used to create this receiver only after a successful store.
    factories = {}
    if library or reads:
        names = {path[-1] for path in paths.values()}
        names.update(name.split('.')[-1] for options in imports.values() for name in options)
        # CPython exposes the same selector class through two public names.
        # Only a directly observed constructor and its own stored result can
        # select the spelling credited for later verified calls.
        loop_types = names.intersection(('SelectorEventLoop', 'EventLoop', 'DefaultEventLoopPolicy'))
        if loop_types and any(item.split('.')[0] == 'asyncio' for group in imports.values() for item in group):
            import asyncio
            for name in loop_types:
                cls = vars(asyncio)[name]
                factories[f'stdlib.asyncio.{name}'] = (cls, cls, 'asyncio', name)
        # pickle re-exports _pickle's classes. Only an observed call to
        # the public constructor establishes this origin for the receiver.
        pickle_types = names.intersection(('Pickler', 'Unpickler'))
        if pickle_types and any(item.split('.')[0] == 'pickle' for group in imports.values() for item in group):
            import _pickle
            for name in pickle_types:
                cls = vars(_pickle)[name]
                factories[f'stdlib.pickle.{name}'] = (cls, cls, 'pickle', name)
        if 'ParserCreate' in names:
            from pyexpat import ParserCreate, XMLParserType
            for module in ('pyexpat', 'xml.parsers.expat'):
                factories[f'stdlib.{module}.ParserCreate'] = (ParserCreate, XMLParserType, module, 'XMLParserType')
        if names.intersection(('blake2b', 'blake2s')):
            from _blake2 import blake2b, blake2s
            for cls in (blake2b, blake2s):
                factories[f'stdlib.hashlib.{cls.__name__}'] = (cls, cls, 'hashlib', cls.__name__)
        if 'SystemRandom' in names:
            from random import SystemRandom
            factories['stdlib.secrets.SystemRandom'] = (SystemRandom, SystemRandom, 'secrets', 'SystemRandom')
    stores = {}
    creating = {}
    origins = {}
    observed = set()
    main = ModuleType('__main__')
    main.__file__ = filename
    scope = vars(main)

    def instrument(code):
        for item in code.co_consts:
            if isinstance(item, CodeType):
                instrument(item)
        events = 0
        if reads:
            loads[code] = dict(attribute_reads(code))
            if loads[code]:
                events |= tool.events.INSTRUCTION
        if not reads or factories:
            ops = list(dis.get_instructions(code))
            for i, op in enumerate(ops):
                if op.opname not in ('CALL', 'CALL_KW'):
                    continue
                calls[code, op.offset] = op.positions
                if factories and i + 2 < len(ops):
                    store, after = ops[i + 1:i + 3]
                    if store.opname in ('STORE_NAME', 'STORE_FAST') and not store.is_jump_target:
                        stores[code, op.offset] = (store.offset, after.offset, store.argval)
                        events |= tool.events.INSTRUCTION
            events |= tool.events.CALL
        if events:
            tool.set_local_events(slot, code, events)

    def instruction(code, offset):
        frame = sys._getframe(1)
        if frame in creating:
            store, after, name, cls, module, export = creating[frame]
            if offset == store:
                creating[frame] = (None, after, name, cls, module, export)
            else:
                del creating[frame]
                if store is None and offset == after:
                    value = frame.f_locals.get(name)
                    if type(value) is cls:
                        origins[id(value)] = (value, module, export)
        if not reads:
            return
        # A failing descriptor jumps to a handler or unwinds the frame. Only
        # credit a read when this same frame reaches its next instruction.
        previous = pending.pop(frame, None)
        if previous is not None and previous[0] == offset:
            _, target, cache, attr = previous
            if cache is None or attr in cache:
                observed.add(target)
        load = loads[code].get(offset)
        if load is None:
            return
        op, root, name, following = load
        namespace = frame.f_globals if op == 'LOAD_GLOBAL' else frame.f_locals
        value = namespace.get(root)
        if op == 'LOAD_NAME' and root not in namespace:
            value = frame.f_globals.get(root)
        member = public_member(value, name, origins)
        if not member:
            return
        target, descriptor = member
        if isinstance(descriptor, (property, MemberDescriptorType, GetSetDescriptorType, _tuplegetter)):
            pending[frame] = (following, target, None, name)
        elif type(descriptor) is cached_property and descriptor.attrname == name:
            # A pre-existing instance attribute bypasses this non-data descriptor.
            cache = getattr(value, '__dict__', None)
            if type(cache) is dict and name not in cache:
                pending[frame] = (following, target, cache, name)

    def record(code, offset, function, first):
        position = calls.get((code, offset))
        if library or reads:
            if position not in paths:
                return
            frame = sys._getframe(1)
            target = library_call(frame, paths[position], imports, function, first, origins)
            if target in factories and (code, offset) in stores:
                factory, cls, module, export = factories[target]
                if function is factory:
                    creating[frame] = (*stores[code, offset], cls, module, export)
            if reads:
                return
        else:
            target = tk_target(sys._getframe(1), position, function, first)
        if target:
            observed.add(target)

    previous = sys.modules['__main__']
    tool.use_tool_id(slot, 'Python coverage')
    try:
        tool.register_callback(slot, tool.events.CALL, record)
        tool.register_callback(slot, tool.events.INSTRUCTION, instruction)
        instrument(program)
        sys.modules['__main__'] = main
        exec(program, scope)
    finally:
        sys.modules['__main__'] = previous
        tool.register_callback(slot, tool.events.CALL, None)
        tool.register_callback(slot, tool.events.INSTRUCTION, None)
        tool.free_tool_id(slot)
    if not library and not reads and not observed:
        raise ValueError(f'No calls observed on {receiver} in {filename}')
    return sorted(observed)


def verified_calls(source, filename, observed, header='# Calls: '):
    lines = source.splitlines()
    requested = lines[1].removeprefix(header).split()
    static = lines[0].removeprefix('# Covers: ').split()
    if (not lines[1].startswith(header) or not requested or len(set(requested)) != len(requested)
            or set(requested).intersection(static) or set(requested) - set(observed)):
        kind = 'reads' if header == '# Reads: ' else 'calls'
        raise ValueError(f'Invalid or unexecuted {kind} in {filename}: {set(requested) - set(observed)}')
    return sorted(requested)


if __name__ == '__main__':
    _, filename, receiver, output = sys.argv
    sys.argv = [filename]
    source = Path(filename).read_text(encoding='utf8')
    targets = observe(source, filename, receiver)
    if receiver == '@reads':
        targets = verified_calls(source, filename, targets, '# Reads: ')
    elif receiver == '@stdlib':
        targets = verified_calls(source, filename, targets)
    Path(output).write_text(json.dumps(targets), encoding='utf8')
