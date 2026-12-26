"""Record direct fixture calls under CPython 3.13.

The ordinary, uninstrumented program supplies the reference stdout. This second
run attributes calls to concrete receiver types, including inherited methods.
It does not count references, untaken branches or calls inside the library.
"""
import ast
import dis
import json
from pathlib import Path
import sys
from types import BuiltinMethodType, CodeType, FunctionType, MethodDescriptorType, MethodType, ModuleType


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


def library_call(frame, path, imports, function, first):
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
    cls = type(value)
    module = cls.__module__
    # Resolve CPython's private implementation modules only when the public
    # package exports the very same concrete class (checked below).
    module = {'_io': 'io', 'pathlib._local': 'pathlib'}.get(module, module)
    namespace = sys.modules.get(module)
    if (module.split('.')[0] not in sys.stdlib_module_names or not isinstance(namespace, ModuleType)
            or vars(namespace).get(cls.__name__) is not cls):
        return None
    descriptor = next((vars(base)[name] for base in cls.__mro__ if name in vars(base)), None)
    if (isinstance(function, BuiltinMethodType) and function.__self__ is value
            and isinstance(descriptor, MethodDescriptorType)
            and descriptor.__get__(value, cls) == function):
        return f'stdlib.{module}.{cls.__name__}.{name}'
    if isinstance(descriptor, staticmethod) and descriptor.__func__ is function:
        return f'stdlib.{module}.{cls.__name__}.{name}'
    if first is value and descriptor is function:
        return f'stdlib.{module}.{cls.__name__}.{name}'
    return None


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
    library = receiver == '@stdlib'
    if library:
        paths, imports = direct_calls(tree)
    else:
        tk_target = tk_calls(tree, receiver)
    program = compile(tree, filename, 'exec')
    tool = sys.monitoring
    slot = tool.COVERAGE_ID
    calls = {}
    observed = set()
    main = ModuleType('__main__')
    main.__file__ = filename
    scope = vars(main)

    def instrument(code):
        for item in code.co_consts:
            if isinstance(item, CodeType):
                instrument(item)
        for op in dis.get_instructions(code):
            if op.opname in ('CALL', 'CALL_KW'):
                calls[code, op.offset] = op.positions
        tool.set_local_events(slot, code, tool.events.CALL)

    def record(code, offset, function, first):
        position = calls.get((code, offset))
        if library:
            if position not in paths:
                return
            target = library_call(sys._getframe(1), paths[position], imports, function, first)
        else:
            target = tk_target(sys._getframe(1), position, function, first)
        if target:
            observed.add(target)

    previous = sys.modules['__main__']
    tool.use_tool_id(slot, 'Python coverage')
    try:
        tool.register_callback(slot, tool.events.CALL, record)
        instrument(program)
        sys.modules['__main__'] = main
        exec(program, scope)
    finally:
        sys.modules['__main__'] = previous
        tool.register_callback(slot, tool.events.CALL, None)
        tool.free_tool_id(slot)
    if not library and not observed:
        raise ValueError(f'No calls observed on {receiver} in {filename}')
    return sorted(observed)


def verified_calls(source, filename, observed):
    lines = source.splitlines()
    requested = lines[1].removeprefix('# Calls: ').split()
    static = lines[0].removeprefix('# Covers: ').split()
    if (not lines[1].startswith('# Calls: ') or not requested or len(set(requested)) != len(requested)
            or set(requested).intersection(static) or set(requested) - set(observed)):
        raise ValueError(f'Invalid or unexecuted calls in {filename}: {set(requested) - set(observed)}')
    return sorted(requested)


if __name__ == '__main__':
    _, filename, receiver, output = sys.argv
    sys.argv = [filename]
    source = Path(filename).read_text(encoding='utf8')
    targets = observe(source, filename, receiver)
    if receiver == '@stdlib':
        targets = verified_calls(source, filename, targets)
    Path(output).write_text(json.dumps(targets), encoding='utf8')
